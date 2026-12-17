#!/bin/sh

writeros_boot_option()
{
    case " $(cat /proc/cmdline) " in
        *" $1 "*) return 0 ;;
    esac
    return 1
}

writeros_root_partition()
{
    local device mountpoint partition
    while read -r _ _ device _ mountpoint _; do
        [ "$mountpoint" = / ] || continue
        partition=$(readlink -f "/sys/dev/block/$device") || return 1
        [ -f "$partition/partition" ] || return 1
        printf '%s\n' "$partition"
        return
    done </proc/self/mountinfo
    return 1
}

# Search the running system's disk, even if another disk has identical labels.
writeros_partition()
{
    local entry partition
    for entry in "$1"/*/uevent; do
        if grep -qx "PARTNAME=$2" "$entry" 2>/dev/null; then
            partition=${entry%/uevent}
            [ -f "$partition/partition" ] || continue
            printf '/dev/%s\n' "${partition##*/}"
            return
        fi
    done
    return 1
}
