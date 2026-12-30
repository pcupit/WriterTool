#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$repo/buildroot-external/board/writeros/x86_64/writeros-efi.sh"

guid=ae574045-04cf-4bd7-aa53-7465ae81647e
another=ae574045-04cf-4bd7-aa53-7465ae81647f
temp=$(mktemp -d)
trap 'rm -f "$temp/calls" "$temp/list" "$temp/next"; rmdir "$temp"' EXIT

efibootmgr()
{
    if [ "$1" = -v ]; then cat "$temp/list"; return; fi
    printf '%s\n' "$*" >>"$temp/calls"
    case "$1:$3" in
        --bootnum:--active)
            sed "s/^Boot$2 /Boot$2* /" "$temp/list" >"$temp/next"
            ;;
        --bootnum:--delete-bootnum)
            sed "/^Boot$2[* ]/d" "$temp/list" >"$temp/next"
            ;;
        --create:*)
            sed 's/^BootOrder: /BootOrder: 0008,/' "$temp/list" >"$temp/next"
            printf 'Boot0008* WriterOS\tHD(1,GPT,%s,0x800,0x20000)/File(\\EFI\\BOOT\\BOOTX64.EFI)\n' "$another" >>"$temp/next"
            ;;
        *) return 1 ;;
    esac
    mv "$temp/next" "$temp/list"
}

cat >"$temp/list" <<EOF
BootOrder: 0000,,0004,0003,0002,0007
Boot0000  WriterOS	HD(1,GPT,$guid,0x800,0x20000)/\EFI\BOOT\BOOTX64.EFI
Boot0002* Other OS HD(1,GPT,$guid,0x800,0x20000)/File(\EFI\BOOT\BOOTX64.EFI)
Boot0003* WriterOS HD(1,GPT,ae574045-04cf-4bd7-aa53-7465ae816440,0x800,0x20000)/File(\EFI\BOOT\BOOTX64.EFI)
Boot0004* WriterOS HD(1,GPT,$guid,0x800,0x20000)/File(\EFI\BOOT\BOOTX64.EFI)
Boot0007* Other disk HD(1,GPT,$guid,0x800,0x20000)/File(\EFI\OTHER\BOOTX64.EFI)
EOF
writeros_register_efi /dev/test "$guid"
test "$(cat "$temp/calls")" = "$(printf '%s\n' '--bootnum 0000 --active' '--bootnum 0004 --delete-bootnum')"
: >"$temp/calls"
writeros_register_efi /dev/test "$guid"
test ! -s "$temp/calls"
: >"$temp/calls"
writeros_register_efi /dev/test "$another"
grep -Fqx -- '--create --disk /dev/test --part 1 --label WriterOS --loader \EFI\BOOT\BOOTX64.EFI' "$temp/calls"
printf '%s\n' 'EFI entry creation, Boot0000 activation, duplicate cleanup, and idempotent reuse: PASS'
