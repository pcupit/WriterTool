#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
variant=production
clean=false
app_mode=
jobs=${WRITEROS_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf '2')}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --dev) variant=development ;;
        --clean) clean=true ;;
        --app|--app-only) app_mode=$1 ;;
        --jobs)
            shift
            jobs=${1:-0}
            ;;
        *) echo "usage: $0 [--dev] [--clean | --app | --app-only] [--jobs N]" >&2; exit 2 ;;
    esac
    if [ "$#" -gt 0 ]; then shift; fi
done
case "$jobs" in
    ''|*[!0-9]*|0*) echo "Build jobs must be a positive integer." >&2; exit 2 ;;
esac
if [ "$clean" = true ] && [ -n "$app_mode" ]; then
    echo "Choose --clean or an application rebuild mode." >&2
    exit 2
fi

if [ "$(uname -s)" != Linux ]; then
    echo "WriterOS images must be built on Linux (WSL2 is supported)." >&2
    exit 2
fi

for tool in make gcc g++ patch perl python3 rsync sed tar sha256sum; do
    command -v "$tool" >/dev/null 2>&1 || {
        echo "Missing build prerequisite: $tool" >&2
        missing=true
    }
done
if [ "${missing:-false}" = true ]; then
    echo "Install the listed packages; this script never invokes sudo." >&2
    exit 2
fi
revision=unrecorded
if command -v git >/dev/null && [ -e "$repo/.git" ] &&
    [ -z "$(git -C "$repo" status --porcelain)" ]; then
    revision=$(git -C "$repo" rev-parse HEAD)
fi
# The upstream Buildroot tarball must report its own version, not the enclosing WriterOS tag.
export GIT_CEILING_DIRECTORIES="$repo${GIT_CEILING_DIRECTORIES:+:$GIT_CEILING_DIRECTORIES}"

# Keep the policy floor for older, pinned dependencies when the host uses CMake 4.
export CMAKE_POLICY_VERSION_MINIMUM="${CMAKE_POLICY_VERSION_MINIMUM:-3.5}"

# Some Ubuntu hosts use uutils. Perl Configure captures date's reproducibility
# warning as shell code, and several package recipes require GNU install.
for tool in install date; do
    if command -v "gnu$tool" >/dev/null 2>&1 && "$tool" --version | grep -q 'uutils'; then
        host_tools="$repo/out/host-tools"
        mkdir -p -- "$host_tools"
        ln -sfn -- "$(command -v "gnu$tool")" "$host_tools/$tool"
        case ":$PATH:" in
            *":$host_tools:"*) ;;
            *) export PATH="$host_tools:$PATH" ;;
        esac
    fi
done

chmod +x "$repo"/buildroot-external/board/writeros/x86_64/post-build.sh \
    "$repo"/buildroot-external/board/writeros/x86_64/post-image.sh
chmod +x "$repo"/buildroot-external/board/writeros/x86_64/writeros-supervisor
chmod +x "$repo"/buildroot-external/board/writeros/x86_64/rootfs-overlay/etc/init.d/S99writeros

buildroot=$(sh "$repo/scripts/fetch-buildroot.sh")
download_root=$(sh "$repo/scripts/fetch-kernel.sh")
if [ "$variant" = production ]; then
    output="$repo/out/buildroot-output"
    defconfig=writeros_x86_64_defconfig
else
    output="$repo/out/buildroot-output-dev"
    defconfig=writeros_x86_64_dev_defconfig
fi

case "$output" in
    "$repo"/out/buildroot-output|"$repo"/out/buildroot-output-dev) ;;
    *) echo "Refusing unexpected output path: $output" >&2; exit 1 ;;
esac
if [ "$clean" = true ] && [ -d "$output" ]; then
    rm -rf -- "$output"
fi
mkdir -p -- "$output"

if [ -n "$app_mode" ] && [ ! -f "$output/.config" ]; then
    echo "Run a normal build before using an application rebuild mode." >&2
    exit 2
fi
make -C "$buildroot" O="$output" BR2_EXTERNAL="$repo/buildroot-external" \
    BR2_DL_DIR="$download_root" "$defconfig"
if [ -n "$app_mode" ]; then
    make -C "$buildroot" O="$output" BR2_EXTERNAL="$repo/buildroot-external" \
        BR2_DL_DIR="$download_root" -j"$jobs" writeros-app-rebuild
    if [ "$app_mode" = --app-only ]; then
        printf 'WriterOS application: %s/target/usr/bin/writeros\n' "$output"
        exit 0
    fi
fi
make -C "$buildroot" O="$output" BR2_EXTERNAL="$repo/buildroot-external" \
    BR2_DL_DIR="$download_root" -j"$jobs"
make -C "$buildroot" O="$output" BR2_EXTERNAL="$repo/buildroot-external" \
    BR2_DL_DIR="$download_root" legal-info

image="$output/images/writeros.img"
if [ ! -f "$image" ]; then
    echo "Build completed without the expected image: $image" >&2
    exit 1
fi
release_dir="$repo/out/release"
mkdir -p -- "$release_dir"
app_version=$(sed -n 's/^WRITEROS_APP_VERSION = //p' "$repo/buildroot-external/package/writeros-app/writeros-app.mk")
milestone=${app_version%%.*}
release_tag=M$milestone
if [ "$app_version" != "$milestone.0.0" ]; then release_tag=$release_tag-$app_version; fi
if [ "$variant" = production ]; then
    release="$release_dir/WriterOS-${release_tag}-x86_64-UEFI.img"
else
    release="$release_dir/WriterOS-${release_tag}-x86_64-UEFI-dev.img"
fi
cp -- "$image" "$release"
(cd "$release_dir" && sha256sum "${release##*/}") >"$release.sha256"
metadata=${release%.img}
make -s --no-print-directory -C "$buildroot" O="$output" BR2_EXTERNAL="$repo/buildroot-external" \
    BR2_DL_DIR="$download_root" show-info >"$output/release-packages.json"
python3 "$buildroot/utils/generate-cyclonedx" --cdx-version 1.6 --project-name WriterOS \
    --project-version "$app_version" --in-file "$output/release-packages.json" --out-file "$metadata.sbom.json"
tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -czf "$metadata.licenses.tar.gz" \
    -C "$output/legal-info" README manifest.csv licenses
{
    printf 'WriterOS %s\nConfiguration %s\n' "$app_version" "$defconfig"
    if [ "$revision" != unrecorded ] &&
        { [ "$revision" != "$(git -C "$repo" rev-parse HEAD)" ] ||
          [ -n "$(git -C "$repo" status --porcelain)" ]; }; then
        echo "Source tree changed during the build." >&2
        exit 1
    fi
    printf 'Git revision %s\n' "$revision"
    printf '\nRelease image\n'
    cat "$release.sha256"
    printf '\nImage components\n'
    (cd "$output/images" && sha256sum bzImage writeros-esp.vfat rootfs.ext2 writeros-data.ntfs)
    printf '\nConfiguration files\n'
    (cd "$repo" && sha256sum "buildroot-external/configs/$defconfig" \
        buildroot-external/board/writeros/x86_64/busybox.config \
        buildroot-external/board/writeros/x86_64/linux.config versions.lock)
    printf '\nPinned sources\n'
    cat "$repo/versions.lock"
} >"$metadata.build.txt"
printf 'WriterOS image: %s\n' "$release"
wc -c "$release"
cat "$release.sha256"

