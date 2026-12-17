#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
version=$(sed -n 's/^pcre2.version=//p' "$repo/versions.lock")
url=$(sed -n 's/^pcre2.url=//p' "$repo/versions.lock")
expected=$(sed -n 's/^pcre2.sha256=//p' "$repo/versions.lock")
downloads="$repo/out/buildroot-dl/pcre2"
archive="$downloads/pcre2-$version.tar.bz2"
source="$repo/out/deps/pcre2-$version"
mkdir -p -- "$downloads" "$repo/out/deps"
if [ ! -f "$archive" ]; then
    curl --fail --location --proto '=https' --tlsv1.2 --output "$archive.part" "$url"
    printf '%s  %s\n' "$expected" "$archive.part" | sha256sum --check --status
    mv -- "$archive.part" "$archive"
fi
printf '%s  %s\n' "$expected" "$archive" | sha256sum --check --status
if [ ! -d "$source" ]; then tar -xjf "$archive" -C "$repo/out/deps"; fi
printf '%s\n' "$source"
