#!/bin/sh
set -eu

fail()
{
    printf '%s\n' "$*" >&2
    exit 2
}

usage()
{
    printf '%s\n' 'Usage: sh scripts/release.sh prepare | draft OWNER/WriterTool'
}

mode=${1:-}
case "$mode" in
    --help|-h) usage; exit 0 ;;
    prepare) [ "$#" -eq 1 ] || fail "The prepare command takes no arguments." ;;
    draft) [ "$#" -eq 2 ] || fail "Supply the approved GitHub repository." ;;
    *) usage >&2; exit 2 ;;
esac

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
cd "$repo"
[ -e .git ] && [ -z "$(git status --porcelain)" ] ||
    fail "Use a clean Git checkout of the intended release commit."
commit=$(git rev-parse HEAD)
version=$(sed -n 's/^WRITEROS_APP_VERSION = //p' buildroot-external/package/writeros-app/writeros-app.mk)
printf '%s\n' "$version" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$' ||
    fail "Set a numeric release version in the WriterOS Buildroot package."
tag=v$version
stem=WriterOS-$tag
assets="out/public-release/$tag"

if [ "$mode" = prepare ]; then
    [ ! -e "$assets" ] || fail "A package already exists at $assets."
    grep -Fqx "# WriterOS $tag" "docs/releases/$tag.md" ||
        fail "Add release notes for $tag before starting the build."
    sh scripts/test-host.sh --ui
    sh scripts/build.sh --clean
    milestone=${version%%.*}
    build_label=M$milestone
    if [ "$version" != "$milestone.0.0" ]; then build_label="$build_label-$version"; fi
    output=out/buildroot-output
    kernel=$(sed -n 's/^linux.version=//p' versions.lock)
    python3 scripts/audit-release-image.py "out/release/WriterOS-$build_label-x86_64-UEFI.img" \
        --host-tools "$output/host" --kernel-extractor "$output/build/linux-$kernel/scripts/extract-vmlinux"
    sh scripts/package-release.sh
    exit 0
fi

repository=$2
printf '%s\n' "$repository" | grep -Eq '^[A-Za-z0-9-]+/[A-Za-z0-9_.-]+$' ||
    fail "Use the GitHub OWNER/REPOSITORY spelling."
case "$(git remote get-url --push origin)" in
    "https://github.com/$repository"|"https://github.com/$repository.git"|\
    "git@github.com:$repository"|"git@github.com:$repository.git"|\
    "ssh://git@github.com/$repository"|"ssh://git@github.com/$repository.git") ;;
    *) fail "The Git push destination for origin does not match $repository." ;;
esac
grep -Fqx "Git revision $commit" "$assets/$stem-build.txt" ||
    fail "The packaged build record does not match this checkout."
manifest="$stem-SHA256SUMS.txt"
set -- "$stem-x86_64.img.xz" "$stem-image-SHA256.txt" "$stem-release-notes.md" \
    "$stem-build.txt" "$stem-sbom.json" "$stem-notices.tar.gz" "$stem-corresponding-source.tar.gz"
expected=$(printf '%s\n' "$@" | LC_ALL=C sort)
recorded=$(cut -c 67- "$assets/$manifest" | LC_ALL=C sort)
[ "$recorded" = "$expected" ] || fail "The package does not list the expected release assets."
(cd "$assets" && sha256sum --strict -c "$manifest")
for asset in "$@" "$manifest"; do
    [ -f "$assets/$asset" ] && [ ! -L "$assets/$asset" ] ||
        fail "Missing regular release asset $asset."
    [ "$(wc -c <"$assets/$asset")" -lt 2147483648 ] ||
        fail "Release asset $asset exceeds GitHub's file size limit."
done

command -v gh >/dev/null || fail "Install and sign in to GitHub CLI in this environment."
gh auth status --hostname github.com
git fetch origin refs/heads/main
git merge-base --is-ancestor "$commit" FETCH_HEAD ||
    fail "The prepared commit is not on the WriterTool main branch."
tagged=$(git rev-parse -q --verify "refs/tags/$tag^{commit}" || true)
if [ -z "$tagged" ]; then
    git tag -a "$tag" -m "WriterOS $tag"
elif [ "$tagged" != "$commit" ]; then
    fail "The local tag $tag points at a different commit."
fi
git push origin "refs/tags/$tag"
set -- "$assets/$1" "$assets/$2" "$assets/$3" "$assets/$4" "$assets/$5" \
    "$assets/$6" "$assets/$7" "$assets/$manifest"
gh release create "$tag" "$@" --repo "$repository" --verify-tag --draft \
    --title "WriterOS $tag" --notes-file "$assets/$stem-release-notes.md"
