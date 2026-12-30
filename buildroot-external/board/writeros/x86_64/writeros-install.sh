#!/bin/sh

. /usr/libexec/writeros-storage.sh
. /usr/libexec/writeros-efi.sh
[ "$(id -u)" -eq 0 ] && writeros_boot_option writeros.install=1 || exit 1

work=/run/writeros-install
source_esp="$work/source-esp"
target_esp="$work/target-esp"
serial=/dev/ttyS0
if ! grep -q '^ttyS0[[:space:]]' /proc/consoles; then serial=; fi

status()
{
    printf '\n%s\n' "$1"
    if [ -n "$serial" ]; then
        printf 'WriterOS installer: %s\n' "$1" 2>/dev/null >"$serial" || :
    fi
}

finish()
{
    if [ "${target_mounted:-}" = yes ]; then
        umount "$target_esp" || status 'Could not unmount the destination EFI partition.'
    fi
    if [ "${source_mounted:-}" = yes ]; then
        umount "$source_esp"
    fi
    sync
    printf '\n%s\n' "$2"
    IFS= read -r _
    "/sbin/$1"
    # Keep BusyBox init from restarting the installer during shutdown.
    while :; do sleep 60; done
}

fail()
{
    status "$1"
    finish poweroff 'Press Enter to shut down. Boot from the USB to try again.'
}

boot_esp_guid()
{
    local partition="$1" uuid type
    [ -b "$partition" ] &&
        [ "$(cat "/sys/class/block/${partition##*/}/partition" 2>/dev/null)" = 1 ] || return 1
    type=$(blkid -p -s PART_ENTRY_TYPE -o value "$partition") || return 1
    printf '%s\n' "$type" | grep -Fixq c12a7328-f81f-11d2-ba4b-00a0c93ec93b || return 1
    uuid=$(blkid -p -s PART_ENTRY_UUID -o value "$partition") || return 1
    writeros_valid_guid "$uuid" && printf '%s\n' "$uuid"
}

find_new_partitions()
{
    local attempt
    for attempt in 1 2 3 4 5; do
        [ "$(readlink -f "/sys/block/$selected")" = "$target_disk" ] &&
            [ "$(cat "$target_disk/diskseq")" = "$sequence" ] || return 1
        # Incremental partition updates can leave the old kernel metadata in place.
        # Reread the complete table before relying on the GPT labels and device nodes.
        if blockdev --rereadpt "$target"; then
            udevadm settle --timeout=2 || :
            if boot_device=$(writeros_partition "$target_disk" WRITEROS_ESP) &&
                root_device=$(writeros_partition "$target_disk" WRITEROS_ROOT) &&
                data_device=$(writeros_partition "$target_disk" WRITEROS_DATA) &&
                [ "$(boot_esp_guid "$boot_device")" = "$esp_uuid" ] &&
                [ "$(blkid -p -s PART_ENTRY_UUID -o value "$root_device")" = "$root_uuid" ] &&
                [ "$(blkid -p -s PART_ENTRY_UUID -o value "$data_device")" = "$data_uuid" ] &&
                [ "$(cat "$target_disk/diskseq")" = "$sequence" ]; then
                return 0
            fi
        fi
        sleep 1
    done
    return 1
}

register_boot()
{
    local result=0
    if ! grep -q ' /sys/firmware/efi/efivars efivarfs ' /proc/mounts &&
        ! mount -t efivarfs efivarfs /sys/firmware/efi/efivars; then
        status 'UEFI variables are unavailable. Try the internal drive in the firmware boot menu.'
        return 1
    fi
    writeros_register_efi "$target" "$esp_uuid" >"$work/efi.log" 2>&1 || result=$?
    cat "$work/efi.log"
    if [ -n "$serial" ]; then cat "$work/efi.log" 2>/dev/null >"$serial" || :; fi
    if [ "$result" -ne 0 ]; then
        status 'UEFI boot registration failed. Try the internal drive in the firmware boot menu.'
        return 1
    fi
    status 'UEFI boot entry ready.'
}

repair_boot()
{
    local boot_device root_device root_uuid item
    boot_device=$(writeros_partition "$target_disk" WRITEROS_ESP) || fail 'There is no WriterOS EFI partition on that drive.'
    root_device=$(writeros_partition "$target_disk" WRITEROS_ROOT) || fail 'There is no WriterOS system partition on that drive.'
    esp_uuid=$(boot_esp_guid "$boot_device") || fail 'Could not verify the internal WriterOS EFI partition.'
    root_uuid=$(blkid -p -s PART_ENTRY_UUID -o value "$root_device") &&
        writeros_valid_guid "$root_uuid" || fail 'Could not verify the internal WriterOS system identifier.'
    mount -t vfat -o ro,nodev,nosuid,noexec "$boot_device" "$target_esp" || fail 'Could not read the internal WriterOS EFI partition.'
    target_mounted=yes
    for item in bzImage EFI/BOOT/BOOTX64.EFI EFI/BOOT/grub.cfg EFI/BOOT/writeros.cfg; do
        [ -s "$target_esp/$item" ] || fail "The existing installation is missing $item."
    done
    grep -Fqx "set writeros_root=$root_uuid" "$target_esp/EFI/BOOT/writeros.cfg" &&
        grep -Fqx 'set writeros_usb=no' "$target_esp/EFI/BOOT/writeros.cfg" ||
        fail 'The internal boot files do not identify the selected WriterOS installation.'
    umount "$target_esp" || fail 'Could not unmount the internal WriterOS EFI partition.'
    target_mounted=no
    if register_boot; then
        status 'Boot entry repair complete.'
    else
        status 'Boot entry repair did not complete.'
    fi
    finish poweroff 'Press Enter to shut down. Remove the USB after shutdown, then turn the computer back on.'
}

target_is_eligible()
{
    local name="$1" path volume holder major_minor removable readonly sectors card
    local mount_id parent_id mounted_device rest
    printf '%s\n' "$name" | grep -Eq '^(sd[a-z]+|nvme[0-9]+n[0-9]+|mmcblk[0-9]+|vd[a-z]+)$' || return 1
    [ -b "/dev/$name" ] || return 1
    path=$(readlink -f "/sys/block/$name") || return 1
    [ "$path" != "$source_disk" ] || return 1
    case "$path" in
        */usb[0-9]*/*|*/virtual/*) return 1 ;;
    esac
    read -r removable <"$path/removable" && [ "$removable" = 0 ] || return 1
    read -r readonly <"$path/ro" && [ "$readonly" = 0 ] || return 1
    read -r sectors <"$path/size" && [ "$sectors" -ge 2097152 ] || return 1
    case "$name" in
        mmcblk*) read -r card <"$path/device/type" && [ "$card" = MMC ] || return 1 ;;
    esac
    for volume in "$path" "$path"/*; do
        [ "$volume" = "$path" ] || [ -f "$volume/partition" ] || continue
        for holder in "$volume"/holders/*; do
            [ ! -e "$holder" ] || return 1
        done
        read -r major_minor <"$volume/dev" || return 1
        while read -r mount_id parent_id mounted_device rest; do
            [ "$major_minor" != "$mounted_device" ] || return 1
        done </proc/self/mountinfo
    done
    # The installer never activates swap. Refuse to proceed if anything else has.
    [ "$(wc -l </proc/swaps)" -eq 1 ]
}

printf '\033[?25h\n'
status 'Install WriterOS on the internal drive'
root_partition=$(writeros_root_partition) || fail 'Could not identify the running system partition.'
source_disk=${root_partition%/*}
case "$source_disk" in
    */usb[0-9]*/*) ;;
    *) fail 'Start the installer by booting a WriterOS USB.' ;;
esac
source_root="/dev/${root_partition##*/}"
source_boot=$(writeros_partition "$source_disk" WRITEROS_ESP) || fail 'Could not find the USB EFI partition.'
read -r root_sectors <"$root_partition/size" || fail 'Could not read the size of the system partition.'
[ "$root_sectors" -gt 0 ] && [ "$((root_sectors % 2048))" -eq 0 ] || fail 'Unexpected source system partition size.'
root_mib=$((root_sectors / 2048))
mkdir -p "$source_esp" "$target_esp" || fail 'Could not prepare the installer work directory.'
mount -t vfat -o ro,nodev,nosuid,noexec "$source_boot" "$source_esp" || fail 'Could not open the USB EFI partition read-only.'
source_mounted=yes
read -r writeros_release </usr/share/writeros/version || fail 'Could not determine the WriterOS release.'
for item in bzImage EFI/BOOT/BOOTX64.EFI EFI/BOOT/grub.cfg; do
    [ -f "$source_esp/$item" ] || fail "The USB is missing $item."
done

printf '\nAvailable internal drives\n'
candidates=
for disk in /sys/block/*; do
    name=${disk##*/}
    target_is_eligible "$name" || continue
    candidates="$candidates $name"
    disk_model=$(cat "$disk/device/model" 2>/dev/null) || disk_model=
    read -r sectors <"$disk/size"
    printf '  %-12s %5s MiB   %s\n' "$name" "$((sectors / 2048))" "$disk_model"
done
[ -n "$candidates" ] || fail 'No writable internal drive of at least 1 GiB was found.'
printf '\nEnter the drive name, or press Enter to cancel: '
IFS= read -r selected || selected=
case "$selected" in
    '')
        status 'Installation canceled. No drive was changed.'
        finish reboot 'Press Enter to reboot into the default USB option.'
        ;;
esac
target_is_eligible "$selected" || fail 'That drive is unavailable or cannot be used as an installation target.'
case "$candidates " in
    *" $selected "*) ;;
    *) fail 'That drive was not in the original list. Restart the installer to refresh the list.' ;;
esac
target="/dev/$selected"
target_disk=$(readlink -f "/sys/block/$selected") || fail 'Could not identify the destination drive.'
read -r sequence <"$target_disk/diskseq" || fail 'Could not verify the destination drive identity.'
disk_model=$(cat "$target_disk/device/model" 2>/dev/null) || disk_model=
read -r sectors <"$target_disk/size" || fail 'Could not read the destination drive size.'
printf '\nSelected drive: %s  %s MiB  %s\n' "$target" "$((sectors / 2048))" "$disk_model"
printf '\nInstalling will erase all partitions and the existing operating system on %s.\n' "$target"
printf 'Type ERASE %s to install.\n' "$selected"
printf 'For an existing WriterOS installation, type REPAIR %s to repair its UEFI entry only.\n' "$selected"
printf 'Press Enter without a command to cancel: '
IFS= read -r confirmation || confirmation=
if [ "$confirmation" != "ERASE $selected" ] && [ "$confirmation" != "REPAIR $selected" ]; then
    status 'Installation canceled. No drive was changed.'
    finish reboot 'Press Enter to reboot into the default USB option.'
fi

target_is_eligible "$selected" || fail 'The destination drive is no longer available.'
[ "$(readlink -f "/sys/block/$selected")" = "$target_disk" ] &&
    [ "$(cat "$target_disk/diskseq")" = "$sequence" ] || fail 'The destination drive changed. Start the installer again.'
if [ "$confirmation" = "REPAIR $selected" ]; then repair_boot; fi
read -r root_uuid </proc/sys/kernel/random/uuid || fail 'Could not generate the installed system identifier.'
read -r esp_uuid </proc/sys/kernel/random/uuid || fail 'Could not generate the EFI partition identifier.'
read -r data_uuid </proc/sys/kernel/random/uuid || fail 'Could not generate the books partition identifier.'
previous_boot=$(writeros_partition "$target_disk" WRITEROS_ESP) || previous_boot=
if previous_uuid=$(boot_esp_guid "$previous_boot"); then esp_uuid=$previous_uuid; fi
sector_bytes=$(blockdev --getss "$target") || fail 'Could not read the destination sector size.'
esp_mib=64
# FAT32 needs room for its minimum cluster count on native 4 KiB sector disks.
[ "$sector_bytes" -le 512 ] || esp_mib=260

status "Preparing $target"
sfdisk --lock=yes --no-tell-kernel --wipe always --wipe-partitions always "$target" <<EOF || fail 'Could not create the destination partitions.'
label: gpt

size=${esp_mib}MiB, type=U, name=WRITEROS_ESP, uuid=$esp_uuid
size=${root_mib}MiB, type=L, name=WRITEROS_ROOT, uuid=$root_uuid
type=EBD0A0A2-B9E5-4433-87C0-68B6B72699C7, name=WRITEROS_DATA, uuid=$data_uuid
EOF
find_new_partitions || fail 'Could not verify the new partitions. No filesystems were written.'
[ "$(blockdev --getsz "$root_device")" = "$root_sectors" ] || fail 'The new system partition does not match the source size.'

status 'Copying the WriterOS system'
cat "$source_root" >"$root_device" && blockdev --flushbufs "$root_device" || fail 'Could not copy the system partition.'
status 'Creating the book storage volume'
mkntfs -Q -q -L 'WriterOS Data' "$data_device" && blockdev --flushbufs "$data_device" || fail 'Could not format the books partition.'
status 'Preparing the internal UEFI boot files'
# The fixed ASCII label also works with the formatter's built-in CP850 table.
if ! mkfs.fat -F 32 -n WRITEROSHD "$boot_device" >"$work/fat.log" 2>&1; then
    cat "$work/fat.log"
    fail 'Could not format the EFI partition.'
fi
mount -t vfat -o nodev,nosuid,noexec "$boot_device" "$target_esp" || fail 'Could not open the new EFI partition.'
target_mounted=yes
mkdir -p "$target_esp/EFI/BOOT" &&
    cp "$source_esp/EFI/BOOT/BOOTX64.EFI" "$source_esp/EFI/BOOT/grub.cfg" "$target_esp/EFI/BOOT/" &&
    cp "$source_esp/bzImage" "$target_esp/" &&
    printf 'set writeros_release=%s\nset writeros_root=%s\nset writeros_usb=no\n' "$writeros_release" "$root_uuid" >"$target_esp/EFI/BOOT/writeros.cfg" ||
    fail 'Could not write the internal UEFI boot files.'
umount "$target_esp" || fail 'Could not flush the new EFI partition.'
target_mounted=no
sync

if register_boot; then
    status 'Installation complete.'
else
    status 'Installation files are ready. UEFI registration needs attention.'
fi
finish poweroff 'Press Enter to shut down. Remove the USB after shutdown, then turn the computer back on.'
