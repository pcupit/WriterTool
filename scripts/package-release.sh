#!/bin/sh
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
cd "$repo"

if [ ! -e .git ] || [ -n "$(git status --porcelain)" ]; then
    echo "Package a clean Git checkout from the intended release commit." >&2
    exit 2
fi

commit=$(git rev-parse HEAD)
version=$(sed -n 's/^WRITEROS_APP_VERSION = //p' buildroot-external/package/writeros-app/writeros-app.mk)
cmake_version=$(sed -n 's/^project(writeros VERSION \([0-9.]*\) .*$/\1/p' app/CMakeLists.txt)
if ! printf '%s\n' "$version" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$' || [ "$cmake_version" != "$version" ]; then
    echo "Buildroot and CMake must share a numeric release version." >&2
    exit 2
fi

tag="v$version"
tagged=$(git rev-parse -q --verify "refs/tags/$tag^{commit}" || true)
if [ -n "$tagged" ] && [ "$tagged" != "$commit" ]; then
    echo "Local tag $tag points at a different commit." >&2
    exit 2
fi

stem="WriterOS-$tag"
milestone=${version%%.*}
internal_tag=M$milestone
if [ "$version" != "$milestone.0.0" ]; then internal_tag="$internal_tag-$version"; fi
build="out/release/WriterOS-$internal_tag-x86_64-UEFI"
legal=out/buildroot-output/legal-info
notes=${1:-"docs/releases/$tag.md"}

if ! grep -Fqx "Git revision $commit" "$build.build.txt" ||
    ! grep -Fqx "Configuration writeros_x86_64_defconfig" "$build.build.txt"; then
    echo "Run sh scripts/build.sh --clean on this commit before packaging." >&2
    exit 2
fi
if [ ! -f "$notes" ] || ! grep -Fqx "# WriterOS $tag" "$notes"; then
    echo "Release notes must start with # WriterOS $tag." >&2
    exit 2
fi
(cd out/release && sha256sum -c "${build##*/}.img.sha256")
sh scripts/audit-image.sh

buildroot_archive="out/downloads/buildroot-$(sed -n 's/^buildroot.version=//p' versions.lock).tar.xz"
buildroot_sha=$(sed -n 's/^buildroot.sha256=//p' versions.lock)
printf '%s  %s\n' "$buildroot_sha" "$buildroot_archive" | sha256sum -c -
if [ ! -d "$legal/sources" ] || [ ! -d "$legal/host-sources" ] ||
    [ -z "$(find "$legal/host-sources" -name 'gcc-*.tar.*' -print -quit)" ]; then
    echo "Buildroot package sources or GCC sources are missing." >&2
    exit 2
fi

parent=out/public-release
destination="$parent/$tag"
mkdir -p "$parent"
if [ -e "$destination" ]; then
    echo "Release assets already exist at $destination." >&2
    exit 2
fi
work=$(mktemp -d "$parent/.package.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
mkdir "$work/assets" "$work/source"
assets="$work/assets"

xz --threads=2 -3 -c "$build.img" >"$assets/$stem-x86_64.img.xz"
xz -t "$assets/$stem-x86_64.img.xz"
raw_sha=$(cut -d ' ' -f 1 "$build.img.sha256")
unpacked_sha=$(xz -dc "$assets/$stem-x86_64.img.xz" | sha256sum)
if [ "${unpacked_sha%% *}" != "$raw_sha" ]; then
    echo "The compressed image does not decode to the verified raw image." >&2
    exit 1
fi
printf '%s  %s\n' "$raw_sha" "$stem-x86_64.img" >"$assets/$stem-image-SHA256.txt"
cp "$notes" "$assets/$stem-release-notes.md"
printf '\nSource commit `%s`\n' "$commit" >>"$assets/$stem-release-notes.md"
cp "$build.build.txt" "$assets/$stem-build.txt"
cp "$build.sbom.json" "$assets/$stem-sbom.json"
cp "$build.licenses.tar.gz" "$assets/$stem-notices.tar.gz"

git archive --format=tar.gz --prefix=WriterOS/ HEAD >"$work/source/WriterOS-$tag.tar.gz"
cp "$buildroot_archive" "$work/source/"
cp "$build.build.txt" "$work/source/BUILD-RECORD.txt"
printf '%s\n' "Source commit $commit" \
    "Extract WriterOS-$tag.tar.gz for the project, build scripts, configurations, and patches." \
    "legal-info contains Buildroot's package sources, patches, configurations, manifests, and notices." \
    "The Buildroot tarball supplies its build rules and additional upstream patches." \
    >"$work/source/README.txt"
tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -czf \
    "$assets/$stem-corresponding-source.tar.gz" -C "$work/source" . -C "$repo/out/buildroot-output" legal-info

(
    cd "$assets"
    for asset in "$stem"-*; do
        if [ "$(wc -c <"$asset")" -ge 2147483648 ]; then
            echo "GitHub requires each release asset to be under 2 GiB: $asset" >&2
            exit 1
        fi
    done
    sha256sum -- "$stem"-* >"$stem-SHA256SUMS.txt"
    sha256sum -c "$stem-SHA256SUMS.txt"
)
mv -- "$assets" "$destination"
printf 'Release assets are ready for local review in %s\n' "$destination"
