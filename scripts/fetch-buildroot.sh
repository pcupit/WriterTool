#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
archive="$repo/out/downloads/buildroot-2025.02.20.tar.xz"
source_dir="$repo/out/buildroot-2025.02.20"
url=https://buildroot.org/downloads/buildroot-2025.02.20.tar.xz
expected=fa79fa606387b3d485a6cfd30eb2302b2cc30775ffb668f2a1269ff4c9674b6b

if [ "$(uname -s)" != Linux ]; then
    echo "WriterOS Buildroot requires Linux (WSL2 is supported)." >&2
    exit 2
fi

mkdir -p -- "$repo/out/downloads" "$repo/out"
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
    echo "Buildroot SHA-256 mismatch: expected $expected, got $actual" >&2
    exit 1
fi

if [ ! -d "$source_dir" ]; then
    tar -xJf "$archive" -C "$repo/out"
fi
if [ ! -f "$source_dir/Makefile" ]; then
    echo "Buildroot extraction is incomplete: $source_dir" >&2
    exit 1
fi
printf '%s\n' "$source_dir"

