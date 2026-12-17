#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cjson_archive="$repo/out/downloads/cJSON-v1.7.19.tar.gz"
cjson_source="$repo/out/deps/cJSON-1.7.19"
cjson_url=https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.19.tar.gz
cjson_sha=7fa616e3046edfa7a28a32d5f9eacfd23f92900fe1f8ccd988c1662f30454562
build="$repo/out/host-build-linux"

if [ "$(uname -s)" != Linux ]; then
    echo "Sanitizer host tests require Linux (WSL2 is supported)." >&2
    exit 2
fi
for tool in cmake ctest cc python3 sha256sum tar; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing host-test prerequisite: $tool" >&2; missing=true; }
done
if [ "${missing:-false}" = true ]; then exit 2; fi

# CMake 4 removed legacy policy compatibility still requested by cJSON 1.7.19.
export CMAKE_POLICY_VERSION_MINIMUM="${CMAKE_POLICY_VERSION_MINIMUM:-3.5}"

mkdir -p -- "$repo/out/downloads" "$repo/out/deps"
if [ ! -f "$cjson_archive" ]; then
    command -v curl >/dev/null 2>&1 || { echo "curl is required to fetch pinned cJSON" >&2; exit 2; }
    curl --fail --location --proto '=https' --tlsv1.2 --output "$cjson_archive.part" "$cjson_url"
    mv -- "$cjson_archive.part" "$cjson_archive"
fi
actual=$(sha256sum "$cjson_archive" | awk '{print $1}')
[ "$actual" = "$cjson_sha" ] || { echo "cJSON SHA-256 mismatch" >&2; exit 1; }
if [ ! -d "$cjson_source" ]; then tar -xzf "$cjson_archive" -C "$repo/out/deps"; fi
pcre2_source=$(sh "$repo/scripts/fetch-pcre2.sh")

cmake -S "$repo/app" -B "$build" \
    -DWRITEROS_CJSON_SOURCE_DIR="$cjson_source" \
    -DWRITEROS_PCRE2_SOURCE_DIR="$pcre2_source" \
    -DWRITEROS_BUILD_TESTS=ON \
    -DWRITEROS_BUILD_TARGET=OFF \
    -DWRITEROS_WARNINGS_AS_ERRORS=ON \
    -DWRITEROS_SANITIZERS=ON \
    -DCMAKE_BUILD_TYPE=Debug
cmake --build "$build" --parallel
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    ctest --test-dir "$build" --output-on-failure
python3 "$repo/scripts/test-schema.py"

