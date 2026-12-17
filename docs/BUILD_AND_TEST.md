# WriterOS build and test records

See the [current build guide](building.md) for a clean checkout, incremental builds, and release commands. The notes below record earlier development builds.

## Supported build host

Buildroot requires Linux. WSL2 with Ubuntu is supported, and the scripts leave package installation to the user. On Windows, the existing QEMU installation can run the finished image directly.

Install the build and test prerequisites on Debian or Ubuntu:

```sh
sudo apt install build-essential bc bzip2 cmake cpio curl file git libncurses-dev \
  perl python3 python3-jsonschema rsync unzip wget xz-utils
```

For Linux-hosted emulation also install `qemu-system-x86` and `ovmf`. Keep Buildroot on a filesystem with working Unix permissions and symbolic links, such as a WSL-native directory.

When WSL imports Windows PATH entries that contain spaces, run Buildroot with a Linux-only PATH, for example `env PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin sh scripts/build.sh --clean`. The build script selects GNU `install` locally on Ubuntu hosts where uutils is the default and GNU `install` is available.

## Build and host tests

From the repository root on Linux:

```sh
sh scripts/test-host.sh
sh scripts/build.sh --clean
sh scripts/audit-image.sh
```

The build script downloads Buildroot 2025.02.20 and Linux 6.12.120 into `out/`, verifies both SHA-256 values before Buildroot runs, builds only through the external tree, and emits:

```text
out/release/WriterOS-M11-x86_64-UEFI.img
out/release/WriterOS-M11-x86_64-UEFI.img.sha256
out/release/WriterOS-M11-x86_64-UEFI.build.txt
out/release/WriterOS-M11-x86_64-UEFI.sbom.json
out/release/WriterOS-M11-x86_64-UEFI.licenses.tar.gz
```

The raw GPT image is the USB-writeable artifact. It contains a 64 MiB FAT EFI system partition, a 384 MiB read-only Linux root filesystem, and a 256 MiB NTFS project volume. Automated project scripts use regular image files.

GRUB loads the kernel and boot configuration from its own EFI partition. The USB configuration uses the image's pinned system partition UUID. An internal installation generates new GPT IDs and records its system partition UUID in its own GRUB configuration. WriterOS mounts the data partition from the disk containing the running system. Recovery makes that partition read-only before mounting.

For a development image with a serial console:

```sh
./scripts/build.sh --dev --clean
```

This produces `out/release/WriterOS-M11-x86_64-UEFI-dev.img`. Run production audits against the production configuration.

## QEMU/OVMF

Use a working copy of the image so the release checksum stays valid. On Linux:

```sh
cp out/release/WriterOS-M11-x86_64-UEFI.img out/writeros-qemu-test.img
sh scripts/run-qemu.sh out/writeros-qemu-test.img
```

On Windows, put the Buildroot image and its checksum in `out\release\`, then run these commands in Windows PowerShell 5.1 or PowerShell 7.

```powershell
Copy-Item out\release\WriterOS-M11-x86_64-UEFI.img out\writeros-qemu-test.img
.\scripts\run-qemu.ps1 out\writeros-qemu-test.img -UsbBoot -Audio
```

The Windows runner checks PATH and `C:\Program Files\qemu`. It uses the firmware pair declared by QEMU's `60-edk2-x86_64.json`. Set `-QemuPath`, `-OvmfCode`, and `-OvmfVars` for other installations. `-Headless` writes serial output to the run directory, and `-QmpPipe` enables a local management pipe for tests. `-Audio` adds an emulated audio device for the Pomodoro bell. With `-Headless`, it records sound to `audio.wav` in the run directory.

Both runners require a regular image file beneath this repository's `out/` directory. With no image argument, they start a fresh USB copy of the current release. Each run copies the firmware variables into a fresh directory beneath `out/` and passes `-nic none`. On Windows, add `-InstallTarget` with a second regular image file of at least 1 GiB under `out/` to test the installer. QEMU attaches that file as an internal SATA drive and boots the USB first. [Installer acceptance checks](../TEST_PLAN.md#milestone-7-internal-drive-installer)

To test external exports on Windows, add `-SyncUsb` with a separate regular image file under `out/` containing a FAT32, exFAT, or NTFS volume. WriterOS sees it as an attached USB drive. [Milestone 11 checks](MILESTONE_11.md#thinkpad-11e-checklist)

Exercise the full scenario from `MILESTONE_01.md`: pointer and keyboard navigation, menus, expand/collapse, add, rename, same-parent move, confirmed recursive delete, explicit save, reboot, and reload. Preserve screenshots and logs under `out/test-evidence/`.

## Production boundaries

The production root filesystem uses BusyBox init, eudev, libinput, libdrm, cJSON, LVGL, and WriterOS. The unprivileged shell includes Bash, Python 3, GNU utilities, Vim, and procps-ng. Python also writes Word and ZIP exports. The desktop and network audit checks for the absence of compositors, display servers, browser engines, SSH, network configuration, and network services.

The kernel retains `CONFIG_NET` solely for Unix-domain sockets and udev/libinput netlink hotplug. `CONFIG_INET`, `CONFIG_IPV6`, `CONFIG_PACKET`, network devices, and wireless support are disabled. This is the documented dependency exception allowed by the specification.

## Release evidence (5 December 2026)

- Build host: Ubuntu 26.04.1 LTS on x86_64 WSL 2, kernel 6.18.58.1, host GCC 15.2.0.
- Pins: Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, and cJSON 1.7.19. The four archives matched versions.lock. Buildroot used GCC 13.4.0, binutils 2.43.1, musl 1.2.6, and GRUB 2.12.
- Build: sh scripts/build.sh --clean initialized the clean output. After fixing the LVGL C++ build request and a target GCC warning, sh scripts/build.sh completed with exit 0. Buildroot savedefconfig showed expected default elisions and ordering changes. Legal info completed with exit 0 and the package manifest was copied to out/test-evidence/manifest.csv.
- Host tests: sh scripts/test-host.sh passed on Ubuntu with ASan/UBSan and 20,223 assertions. It covered directory fsync failure, symlink rejection, and file permissions. Schema validation passed. Windows CTest passed the 20,205-assertion core suite and framebuffer smoke checks at 1024×600, 1280×720, 1366×768, and 1920×1080 with MSVC 19.42 /W4 /WX.
- Image: out/release/WriterOS-M1-x86_64-UEFI.img is 739,266,560 bytes. SHA-256 is fbc2594c2c278ee0c8830e7abd6d44a4a19d8e0a3631158b0a0dcdb0891b33e9. GPT headers and partition tables passed CRC verification. Repeating genimage in a fresh output directory from the same built components produced byte-identical output.
- Production audit: sh scripts/audit-image.sh exited 0. Root filesystem checks and the legal manifest show no network packages or startup scripts. WriterOS links to cJSON, LVGL, libdrm, libinput, libudev, and musl libc. The retained Unix-domain/netlink kernel support is documented above.
- Windows QEMU 11.1.0 (v11.1.0-12130-ge470268ff4), Q35/TCG. It used C:\Program Files\qemu\share\edk2-x86_64-code.fd and C:\Program Files\qemu\share\edk2-i386-vars.fd, with per-VM copies of the variables. Cold boots of the final image reached input initialization in 16.33 s and 16.08 s while two tests ran concurrently. Both used -nic none, with an empty QEMU network inventory. The shell used /dev/dri/card0, connector 37, at 1280×720, with the USB tablet and keyboard detected.
- Disk full: on a disposable image with the same WriterOS binary, an ENOSPC error appeared in the shell, the unsaved edit remained in memory, and navigation and the reload dialog worked. The primary JSON had the same SHA-256 before and after. Evidence is under out/test-evidence/full-200fd5a2/.
- Final image interaction test: pointer reached the four edges, the menus opened by mouse and keyboard, and the Organizer supported add, rename, same-parent reordering, canceled delete, and confirmed recursive delete. Save survived application restart and a warm reboot, and File > Reload showed the saved book. The warm reboot took 9.59 s to input initialization. The saved order and UUIDs were checked from the emulated data partition. Screenshots and serial output are in out/test-evidence/exercise-4ca76a4c/.
- Stress and hotplug: QEMU detected USB keyboard insertion and removal. The harness sent 500 expand/collapse/select operations and 100 mutation/save iterations. The final primary and prior backup show different sibling positions for the same page UUID, and QEMU remained responsive after a 60-second idle smoke test. Evidence is in out/test-evidence/stress-1d38f916/.
- Recovery: the shell offered a valid backup for a deliberately malformed book. After explicit recovery and another cold boot, the primary matched the backup and the preserved corrupt file matched the malformed fixture byte for byte. Screenshots and serial logs are under out/test-evidence/recover-ca1b9110/ and out/test-evidence/recover-a3a56196/.
- Pending extended checks: a second full from-scratch toolchain build, the 30-minute idle/resource measurements, separately forced process-crash backoff, and a read-only data mount test. The final image assembly was repeated separately as described above.
- ThinkPad 11e hardware remains untested. All image writes were to regular test files. No physical media was written.
