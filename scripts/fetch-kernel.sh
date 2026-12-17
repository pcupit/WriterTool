#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
download_root="$repo/out/buildroot-dl"
archive="$download_root/linux/linux-6.12.120.tar.xz"
url=https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.12.120.tar.xz
expected=00cef364529fbbb19aa0b69b28292af615d60d395caff411c76c753e3292ac24

if [ "$(uname -s)" != Linux ]; then
    echo "WriterOS kernel preparation requires Linux (WSL2 is supported)." >&2
    exit 2
fi

mkdir -p -- "$download_root/linux"
if [ ! -f "$archive" ]; then
    if command -v curl >/dev/null 2>&1; then
        curl --fail --location --proto '=https' --tlsv1.2 --output "$archive.part" "$url"
    elif command -v wget >/dev/null 2>&1; then
        wget --https-only --output-document="$archive.part" "$url"
    else
        echo "Install curl or wget; no package is installed automatically." >&2
        exit 2
    fi
    mv -- "$archive.part" "$archive"
fi

actual=$(sha256sum "$archive" | awk '{print $1}')
if [ "$actual" != "$expected" ]; then
    echo "Linux SHA-256 mismatch: expected $expected, got $actual" >&2
    exit 1
fi
printf '%s\n' "$download_root"
