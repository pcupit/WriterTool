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
for forbidden in usr/bin/ssh usr/sbin/sshd usr/sbin/httpd usr/bin/wget usr/bin/curl \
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
   grep -Ei '(^|/)([^/]*-net-[^/]*\.rules|(lib)?(SDL|X11|Xcb|wayland-|Qt[56]|gtk)[^/]*|udhcpc|udhcpc6|udhcpd|dropbear|telnetd|telnet|ftpd|ftpget|httpd|wget|curl|sshd)(/|$)'; then
    echo "Forbidden runtime artifact found in the production filesystem" >&2
    exit 1
fi
if grep -E '^CONFIG_(INET|IPV6|PACKET|NETDEVICES|WLAN|WIRELESS|BT)=[ym]$' "$kernel_config"; then
    echo "Unexpected production kernel networking capability" >&2
    exit 1
fi
command -v readelf >/dev/null || { echo "Install the host binutils package for readelf." >&2; exit 2; }
dependencies=$(readelf -d "$target/usr/bin/writeros")
printf '%s\n' "$dependencies" | grep '(NEEDED)'
if printf '%s\n' "$dependencies" | grep '(NEEDED)' | grep -Eiv '\[(libc\.so|libm\.so|libgcc_s\.so|libdrm\.so|libinput\.so|libudev\.so|libcjson\.so|liblvgl\.so|libpcre2-8\.so)(\.[0-9]+)*\]'; then
    echo "Unexpected WriterOS dynamic dependency" >&2
    exit 1
fi
echo "Production desktop/network file audit: PASS"

