#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output=${1:-"$repo/out/buildroot-output"}
target="$output/target"
manifest="$output/build/packages-file-list.txt"
legal_manifest="$output/legal-info/manifest.csv"

[ -d "$target" ] || { echo "Buildroot target directory not found: $target" >&2; exit 2; }

kernel_config="$output/build/linux-6.12.120/.config"
if [ ! -f "$kernel_config" ] || [ ! -f "$manifest" ] || [ ! -f "$legal_manifest" ] || [ ! -x "$target/usr/bin/writeros" ]; then
    echo "The production build is incomplete: kernel config, file manifest, or WriterOS missing." >&2
    exit 2
fi

for required in bin/bash bin/top bin/vi usr/bin/python3 usr/bin/zip usr/bin/unzip usr/libexec/writeros-console; do
    test -x "$target/$required" || { echo "Missing shell executable: /$required" >&2; exit 1; }
done
test -r "$target/usr/libexec/writeros-export-book" || { echo "Missing book export helper" >&2; exit 1; }
for helper in writeros-login writeros-network writeros-dhcp writeros-efi.sh; do
    test -r "$target/usr/libexec/$helper" || { echo "Missing network, login, or EFI helper: $helper" >&2; exit 1; }
done
grep -Fqx '[Incoming]' "$target/etc/writeros-smb.conf"
for tool in smbd smbpasswd ip udhcpc rfkill wpa_supplicant; do
    if [ ! -x "$target/usr/sbin/$tool" ] && [ ! -x "$target/sbin/$tool" ] &&
       [ ! -x "$target/usr/bin/$tool" ] && [ ! -x "$target/bin/$tool" ]; then
        echo "Missing wired sharing tool: $tool" >&2
        exit 1
    fi
done
if find "$target/etc/init.d" -type f \( -iname '*hostapd*' -o -iname '*dnsmasq*' -o -iname '*network*' -o -iname '*smb*' -o -iname '*wpa_supplicant*' \) -print | grep .; then
    echo "A network service is configured to start at boot" >&2
    exit 1
fi
for forbidden in usr/bin/ssh usr/sbin/sshd usr/sbin/httpd usr/bin/wget usr/bin/curl \
                 usr/libexec/writeros-hotspot usr/libexec/writeros-book-sharing usr/libexec/writeros-transfer \
                 usr/bin/Xorg usr/bin/wayland-scanner usr/lib/libSDL2.so usr/lib/libgtk-3.so; do
    if [ -e "$target/$forbidden" ]; then
        echo "Forbidden production artifact: /$forbidden" >&2
        exit 1
    fi
done
if [ -e "$target/etc/network" ] ||
   find "$target/etc" -type f \( -name '*network*' -o -name 'sshd_config' -o -name 'resolv.conf' \) -print | grep .; then
    echo "Unexpected production network configuration found" >&2
    exit 1
fi
# The build manifest is captured before finalize strips development headers.
# Check package names there, and check installed paths in the final tree.
if cut -d , -f 1 "$manifest" | sort -u | grep -v '^python3$' | grep -Ei '(sdl|x11|wayland|qt[56]|gtk|python|openssh|dropbear|dhcp|connman|networkmanager)'; then
    echo "Forbidden package matched the production manifest" >&2
    exit 1
fi
if grep -Ei '^"(ifupdown(-scripts)?|netifrc|networkmanager|connman|dropbear|openssh|dhcpcd)"[[:space:]]*,' "$legal_manifest"; then
    echo "Unexpected network package in the selected production packages" >&2
    exit 1
fi
# Vim ships syntax and indentation scripts named after external libraries.
# Audit the actual display and network components separately from these text files.
if find "$target" \( -type f -o -type l \) -printf '%P\n' | \
   grep -Ev '^usr/share/vim/vim[0-9]+/(syntax|indent)/[^/]+\.vim$' | \
   grep -Ei '(^|/)([^/]*-net-[^/]*\.rules|(lib)?(SDL|X11|Xcb|wayland-|Qt[56]|gtk)[^/]*|hostapd|hostapd_cli|dnsmasq|iw|udhcpc6|udhcpd|dropbear|telnetd|telnet|ftpd|ftpget|httpd|wget|curl|sshd)(/|$)'; then
    echo "Forbidden runtime artifact found in the production filesystem" >&2
    exit 1
fi
if ! grep -q '^CONFIG_INET=y$' "$kernel_config" || ! grep -q '^CONFIG_ETHERNET=y$' "$kernel_config" ||
   ! grep -q '^CONFIG_CFG80211=y$' "$kernel_config" ||
   grep -E '^CONFIG_(IPV6|BT|VIRTIO_NET)=[ym]$' "$kernel_config" ||
   grep -q '^BR2_PACKAGE_WPA_SUPPLICANT_AP_SUPPORT=y$' "$output/.config"; then
    echo "Production kernel networking does not match the LAN client configuration" >&2
    exit 1
fi
module_dependencies="$target/lib/modules/6.12.120/modules.dep"
for driver in e1000 e1000e r8169 cdc_ether r8152 ax88179_178a iwlwifi iwlmvm ath9k_htc; do
    if ! grep -Eq "/$driver\.ko(\.[[:alnum:]]+)?:" "$module_dependencies"; then
        echo "Missing LAN driver in the installed module index: $driver" >&2
        exit 1
    fi
done
test -s "$target/lib/firmware/iwlwifi-9260-th-b0-jf-b0-46.ucode" || {
    echo "Missing Intel 9260 firmware" >&2
    exit 1
}
modprobe_path=$(sed -n 's/^CONFIG_MODPROBE_PATH="\([^"]*\)"$/\1/p' "$kernel_config")
if [ "$modprobe_path" != /sbin/modprobe ] || [ ! -x "$target$modprobe_path" ]; then
    echo "Missing module loader at the production kernel's modprobe path" >&2
    exit 1
fi
for firmware in rtl8168h-2.fw rtl8153a-4.fw; do
    if [ ! -s "$target/lib/firmware/rtl_nic/$firmware" ]; then
        echo "Missing Realtek Ethernet firmware: $firmware" >&2
        exit 1
    fi
done
command -v readelf >/dev/null || { echo "Install the host binutils package for readelf." >&2; exit 2; }
udev="$target/sbin/udevd"
if [ ! -e "$udev" ]; then udev="$target/usr/sbin/udevd"; fi
if ! readelf -d "$udev" | grep -Eq '\[libkmod\.so'; then
    echo "eudev is missing Ethernet module loading support" >&2
    exit 1
fi
dependencies=$(readelf -d "$target/usr/bin/writeros")
printf '%s\n' "$dependencies" | grep '(NEEDED)'
if printf '%s\n' "$dependencies" | grep '(NEEDED)' | grep -Eiv '\[(libc\.so|libm\.so|libgcc_s\.so|libdrm\.so|libinput\.so|libudev\.so|libcjson\.so|liblvgl\.so|libpcre2-8\.so)(\.[0-9]+)*\]'; then
    echo "Unexpected WriterOS dynamic dependency" >&2
    exit 1
fi
echo "Production desktop/network file audit: PASS"

