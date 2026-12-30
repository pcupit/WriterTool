#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
out="$repo/out"
if [ -L "$out" ]; then
    echo "Refusing a symlink at repository output directory: $out" >&2
    exit 2
fi
default_image="$out/release/WriterOS-M15-15.1.2-x86_64-UEFI.img"
image_arg=${1:-"$default_image"}
image=$(realpath -e -- "$image_arg" 2>/dev/null || true)

if [ -z "$image" ] || [ ! -f "$image" ] || [ -b "$image" ]; then
    echo "Refusing non-regular image: $image_arg" >&2
    exit 2
fi
case "$image" in
    "$out"/*) ;;
    *) echo "Refusing image outside repository output directory: $image" >&2; exit 2 ;;
esac
command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo "qemu-system-x86_64 is not installed" >&2; exit 2; }

find_firmware() {
    for candidate in "$@"; do
        if [ -f "$candidate" ]; then printf '%s\n' "$candidate"; return 0; fi
    done
    return 1
}

code=${OVMF_CODE:-}
vars_template=${OVMF_VARS:-}
if [ -z "$code" ]; then
    code=$(find_firmware /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/OVMF/OVMF_CODE.fd \
        /usr/share/edk2/x64/OVMF_CODE.fd) || true
fi
if [ -z "$vars_template" ]; then
    vars_template=$(find_firmware /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/OVMF/OVMF_VARS.fd \
        /usr/share/edk2/x64/OVMF_VARS.fd) || true
fi
if [ ! -f "${code:-}" ] || [ ! -f "${vars_template:-}" ]; then
    echo "OVMF firmware was not found; set OVMF_CODE and OVMF_VARS to regular files." >&2
    exit 2
fi

state_dir=$(mktemp -d "$out/qemu.XXXXXXXX")
vars="$state_dir/OVMF_VARS.fd"
cp -- "$vars_template" "$vars"

escape_drive_path() { printf '%s' "$1" | sed 's/,/,,/g'; }

if [ -z "${1:-}" ]; then
    boot_copy="$state_dir/${image##*/}"
    cp -- "$image" "$boot_copy"
    set -- -drive "file=$(escape_drive_path "$boot_copy"),format=raw,if=none,id=writeros-system" \
        -device usb-storage,drive=writeros-system,removable=on,bootindex=1
else
    set -- -drive "file=$(escape_drive_path "$image"),format=raw,if=virtio"
fi

exec qemu-system-x86_64 \
    -machine q35,accel=kvm:tcg \
    -m 1024 -cpu max \
    -drive "if=pflash,format=raw,readonly=on,file=$(escape_drive_path "$code")" \
    -drive "if=pflash,format=raw,file=$(escape_drive_path "$vars")" \
    -vga none -device virtio-vga,xres=1280,yres=720 \
    -display gtk,zoom-to-fit=on \
    -device qemu-xhci "$@" -device usb-tablet -device usb-kbd \
    -nic none -serial stdio

