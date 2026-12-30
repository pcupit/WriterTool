#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Position = 0)] [string] $Image,
    [string] $QemuPath,
    [string] $OvmfCode = $env:OVMF_CODE,
    [string] $OvmfVars = $env:OVMF_VARS,
    [switch] $Headless,
    [switch] $Audio,
    [switch] $UsbBoot,
    [switch] $Nvme,
    [string] $InstallTarget,
    [string] $SyncUsb,
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9-]{0,63}$')] [string] $QmpPipe
)

$ErrorActionPreference = 'Stop'
$repo = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '..')).FullName
$out = Join-Path $repo 'out'
$useReleaseCopy = -not $Image
if ($useReleaseCopy) {
    $Image = Join-Path $out 'release\WriterOS-M15-15.1.2-x86_64-UEFI.img'
    $UsbBoot = $true
}

function Get-ImageFile([string] $Path) {
    # Restrict Windows device namespaces, alternate data streams and reparse points.
    $file = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    $outPrefix = "$out\"
    if ($file -isnot [IO.FileInfo] -or
        $file.FullName -notmatch '^[A-Za-z]:\\[^:]+$' -or
        -not $file.FullName.StartsWith($outPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Expected a regular image file below $out. Received $Path"
    }
    for ($item = $file; $item.FullName -ne $repo; $item = Get-Item -LiteralPath (Split-Path -LiteralPath $item.FullName) -Force) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Reparse points are disallowed in image paths. Found $($item.FullName)"
        }
    }
    return $file
}
$imageFile = Get-ImageFile $Image
$targetFile = $null
if ($InstallTarget) {
    if (-not $UsbBoot) { throw 'Use -UsbBoot with -InstallTarget.' }
    $targetFile = Get-ImageFile $InstallTarget
    if ($targetFile.FullName -eq $imageFile.FullName -or $targetFile.Length -lt 1GB) {
        throw 'Use a separate disposable image file of at least 1 GiB as the install target.'
    }
}
$syncFile = $null
if ($SyncUsb) {
    $syncFile = Get-ImageFile $SyncUsb
    if ($syncFile.FullName -eq $imageFile.FullName -or ($targetFile -and $syncFile.FullName -eq $targetFile.FullName)) {
        throw 'Use a separate disposable image file for USB synchronisation.'
    }
}

if (-not $QemuPath) {
    $installed = Get-Command qemu-system-x86_64.exe -CommandType Application -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($installed) { $QemuPath = $installed.Source }
    else { $QemuPath = Join-Path $env:ProgramFiles 'qemu\qemu-system-x86_64.exe' }
}
$qemu = (Get-Item -LiteralPath $QemuPath).FullName
$share = Join-Path (Split-Path -LiteralPath $qemu) 'share'
if (-not $OvmfCode -and -not $OvmfVars) {
    $OvmfCode = Join-Path $share 'edk2-x86_64-code.fd'
    $OvmfVars = Join-Path $share 'edk2-i386-vars.fd'
}
if (-not $OvmfCode -or -not $OvmfVars) {
    throw 'Provide both -OvmfCode and -OvmfVars when overriding the bundled firmware.'
}
$code = Get-Item -LiteralPath $OvmfCode -ErrorAction SilentlyContinue
$varsTemplate = Get-Item -LiteralPath $OvmfVars -ErrorAction SilentlyContinue
if ($code -isnot [IO.FileInfo] -or $varsTemplate -isnot [IO.FileInfo]) {
    throw 'Provide a matching firmware pair with -OvmfCode and -OvmfVars.'
}

$state = New-Item -ItemType Directory -Path (Join-Path $out ('qemu-' + [guid]::NewGuid()))
$vars = Join-Path $state.FullName 'OVMF_VARS.fd'
Copy-Item -LiteralPath $varsTemplate.FullName -Destination $vars
$bootImage = $imageFile.FullName
if ($useReleaseCopy) {
    $bootImage = Join-Path $state.FullName $imageFile.Name
    Copy-Item -LiteralPath $imageFile.FullName -Destination $bootImage
}
$codeOption = $code.FullName.Replace(',', ',,')
$varsOption = $vars.Replace(',', ',,')
$imageOption = $bootImage.Replace(',', ',,')
# M13-01: SDL preserves the guest mode when the Windows QEMU window opens.
$display = 'sdl'
$videoDevice = 'virtio-vga,xres=1680,yres=1050'
$serial = 'stdio'
if ($Headless) {
    $display = 'none'
    # Keep the screen coordinates used by the headless QEMU tests.
    $videoDevice = 'virtio-vga,xres=1280,yres=720'
    $serial = 'file:' + (Join-Path $state.FullName 'serial.log')
    Write-Output "QEMU state and serial output: $($state.FullName)"
}
$monitor = @('-monitor', 'none')
if ($QmpPipe) { $monitor += @('-qmp', "pipe:$QmpPipe") }
$sound = @()
$recording = $null
if ($Audio) {
    $audioDevice = 'dsound,id=writeros-audio'
    if ($Headless) {
        $recording = Join-Path $state.FullName 'audio.wav'
        $audioPath = $recording.Replace(',', ',,')
        $audioDevice = "wav,id=writeros-audio,path=$audioPath"
    }
    $sound = @('-audiodev', $audioDevice, '-device', 'intel-hda', '-device', 'hda-output,audiodev=writeros-audio')
}
$storage = @('-drive', "file=$imageOption,format=raw,if=virtio")
if ($UsbBoot) {
    $storage = @('-drive', "file=$imageOption,format=raw,if=none,id=writeros-system",
                 '-device', 'usb-storage,drive=writeros-system,removable=on,bootindex=1')
}
elseif ($Nvme) {
    $storage = @('-drive', "file=$imageOption,format=raw,if=none,id=writeros-system",
                 '-device', 'nvme,drive=writeros-system,serial=WRITEROS-NVME,bootindex=1')
}
if ($targetFile) {
    $targetOption = $targetFile.FullName.Replace(',', ',,')
    $targetDevice = 'ide-hd,drive=writeros-install-target,bus=ide.0,bootindex=2'
    if ($Nvme) { $targetDevice = 'nvme,drive=writeros-install-target,serial=WRITEROS-NVME,bootindex=2' }
    $storage += @('-drive', "file=$targetOption,format=raw,if=none,id=writeros-install-target",
                  '-device', $targetDevice)
}
if ($syncFile) {
    $syncOption = $syncFile.FullName.Replace(',', ',,')
    $storage += @('-drive', "file=$syncOption,format=raw,if=none,id=writeros-sync-usb",
                  '-device', 'usb-storage,drive=writeros-sync-usb,removable=on')
}
& $qemu -machine 'q35,accel=tcg' -m 1024 -cpu max `
    -drive "if=pflash,format=raw,readonly=on,file=$codeOption" `
    -drive "if=pflash,format=raw,file=$varsOption" `
    -vga none -device $videoDevice -display $display `
    -device qemu-xhci @storage -device usb-tablet -device usb-kbd -nic none -serial $serial @monitor @sound
$qemuExit = $LASTEXITCODE

# Some QEMU versions leave the chunk lengths blank after guest power-off.
if ($recording -and (Test-Path -LiteralPath $recording -PathType Leaf)) {
    $wave = [IO.File]::Open($recording, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite)
    try {
        $header = New-Object byte[] 44
        $dataLength = $wave.Length - 44
        if ($dataLength -gt 0 -and $wave.Length -le [uint32]::MaxValue -and
            $wave.Read($header, 0, $header.Length) -eq $header.Length -and
            [Text.Encoding]::ASCII.GetString($header, 0, 4) -eq 'RIFF' -and
            [Text.Encoding]::ASCII.GetString($header, 8, 8) -eq 'WAVEfmt ' -and
            [Text.Encoding]::ASCII.GetString($header, 36, 4) -eq 'data' -and
            [BitConverter]::ToUInt32($header, 40) -eq 0) {
            $wave.Position = 4
            $wave.Write([BitConverter]::GetBytes([uint32]($wave.Length - 8)), 0, 4)
            $wave.Position = 40
            $wave.Write([BitConverter]::GetBytes([uint32]$dataLength), 0, 4)
        }
    }
    finally { $wave.Dispose() }
}
exit $qemuExit
