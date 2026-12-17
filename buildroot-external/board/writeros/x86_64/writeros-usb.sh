#!/bin/sh

. /usr/libexec/writeros-storage.sh
log=/dev/console
[ -c /dev/ttyS0 ] && log=/dev/ttyS0
root_partition=$(writeros_root_partition) || exit 1
system_disk=${root_partition%/*}
volumes=/run/writeros-usb
requests=/run/writeros-usb-eject
state=/run/writeros-usb-state
mkdir -p "$volumes" "$requests" "$state" || exit 1
chown writeros:writeros "$requests" && chmod 0700 "$requests" || exit 1
uid=$(id -u writeros) && gid=$(id -g writeros) || exit 1
common="nodev,nosuid,noexec,noatime,uid=$uid,gid=$gid,dmask=0077,fmask=0177"

usb_identity()
{
    partition=$(readlink -f "/sys/class/block/$1") || return 1
    [ -b "/dev/$1" ] && [ -f "$partition/dev" ] || return 1
    disk=$partition
    [ ! -f "$partition/partition" ] || disk=${partition%/*}
    case "$disk" in
        "$system_disk") return 1 ;;
        */usb[0-9]*/*) ;;
        *) return 1 ;;
    esac
    cat "$disk/diskseq"
}

while :; do
    for stamp in "$state"/*; do
        [ -f "$stamp" ] || continue
        name=${stamp##*/}
        if [ "$(usb_identity "$name")" != "$(cat "$stamp")" ]; then
            if grep -q " $volumes/$name " /proc/mounts; then
                # A physically removed device cannot be flushed. Drop its stale mount.
                umount -l "$volumes/$name" || continue
            fi
            rm -f "$stamp" "$requests/$name"
            rmdir "$volumes/$name" 2>/dev/null || :
        elif [ -f "$requests/$name" ]; then
            rm -f "$requests/$name"
            if umount "$volumes/$name"; then
                rmdir "$volumes/$name"
                echo "WriterOS: USB ejected $name" >"$log"
            fi
        fi
    done
    for path in /sys/class/block/sd*; do
        [ -e "$path" ] || continue
        name=${path##*/}
        [ ! -f "$state/$name" ] || continue
        identity=$(usb_identity "$name") || continue
        device=/dev/$name
        partition_type=$(blkid -p -s PART_ENTRY_TYPE -o value "$device" 2>/dev/null)
        case "$partition_type" in
            c12a7328-f81f-11d2-ba4b-00a0c93ec93b|0xef) continue ;;
        esac
        case "$(blkid -p -s TYPE -o value "$device" 2>/dev/null)" in
            ntfs) filesystem=ntfs3; options="$common,windows_names,iocharset=utf8" ;;
            vfat) filesystem=vfat; options="$common,utf8" ;;
            exfat) filesystem=exfat; options="$common,iocharset=utf8" ;;
            *) continue ;;
        esac
        printf '%s\n' "$identity" >"$state/$name" || continue
        mkdir "$volumes/$name" || continue
        rm -f "$requests/$name"
        if mount -t "$filesystem" -o "rw,$options" "$device" "$volumes/$name" 2>"$log"; then
            echo "WriterOS: USB mounted $name ($filesystem)" >"$log"
        else
            rmdir "$volumes/$name"
        fi
    done
    sleep 1
done
