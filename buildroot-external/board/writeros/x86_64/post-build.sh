#!/bin/sh
set -eu

board_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

# The generic skeleton provides resolver/network placeholders for broad-purpose
# systems. The wired sharing controller is the sole entry point for network services.
rm -f -- "$TARGET_DIR/etc/resolv.conf" "$TARGET_DIR/etc/init.d/S40network" \
    "$TARGET_DIR"/etc/init.d/S*hostapd "$TARGET_DIR"/etc/init.d/S*dnsmasq \
    "$TARGET_DIR/etc/init.d/S91smb" \
    "$TARGET_DIR"/etc/init.d/S*wpa_supplicant \
    "$TARGET_DIR/etc/hostapd.conf" "$TARGET_DIR/etc/dnsmasq.conf"
# The system partition is read-only and the data partition mounts in S99writeros.
rm -f -- "$TARGET_DIR/etc/init.d/S01seedrng"
network_dir="$TARGET_DIR/etc/network"
rm -f -- "$network_dir/interfaces" "$network_dir/interfaces.d/.empty" \
    "$network_dir/nfs_check" "$network_dir/if-pre-up.d/wait_iface"
for dir in interfaces.d if-pre-up.d if-up.d if-down.d if-post-down.d; do
    rmdir -- "$network_dir/$dir" 2>/dev/null || true
done
rmdir -- "$network_dir" 2>/dev/null || true
rm -f -- "$TARGET_DIR/lib/udev/rules.d/75-net-description.rules" \
    "$TARGET_DIR/lib/udev/rules.d/80-net-name-slot.rules" \
    "$TARGET_DIR/lib/udev/rules.d/81-net-dhcp.rules"

if [ ! -d "$BINARIES_DIR/efi-part/EFI/BOOT" ]; then
    echo "WriterOS: GRUB EFI output is missing" >&2
    exit 1
fi

for tool in sfdisk mkfs.fat mkntfs efibootmgr; do
    if [ ! -x "$TARGET_DIR/sbin/$tool" ] && [ ! -x "$TARGET_DIR/usr/sbin/$tool" ]; then
        echo "WriterOS: required installer tool $tool is missing from the target" >&2
        exit 1
    fi
done

install -m 0644 "$board_dir/grub.cfg" "$BINARIES_DIR/efi-part/EFI/BOOT/grub.cfg"
install -d -m 0555 "$TARGET_DIR/data"
install -d -m 0755 "$TARGET_DIR/usr/sbin"
install -m 0755 "$board_dir/writeros-supervisor" "$TARGET_DIR/usr/sbin/writeros-supervisor"
install -m 0755 "$board_dir/writeros-install.sh" "$TARGET_DIR/usr/sbin/writeros-install"
install -m 0755 "$board_dir/writeros-usb.sh" "$TARGET_DIR/usr/sbin/writeros-usb"
install -D -m 0644 "$board_dir/writeros-storage.sh" "$TARGET_DIR/usr/libexec/writeros-storage.sh"
install -D -m 0644 "$board_dir/writeros-efi.sh" "$TARGET_DIR/usr/libexec/writeros-efi.sh"
install -D -m 0755 "$board_dir/writeros-bell.sh" "$TARGET_DIR/usr/libexec/writeros-bell"
install -D -m 0755 "$board_dir/writeros-dhcp.sh" "$TARGET_DIR/usr/libexec/writeros-dhcp"

