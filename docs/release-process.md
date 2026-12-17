# Prepare and publish a release

The public release version follows `WRITEROS_APP_VERSION` in the Buildroot package and the CMake project version shown by **Help → About WriterOS**. Use the same version in `CHANGELOG.md`, the release notes, and the local `v<VERSION>` tag. This release uses **11.0.0** following the established milestone numbering.

## Prepare a candidate locally

1. Update the versions and create `docs/releases/v<VERSION>.md`. Review the source diff, existing history where available, test fixtures, and screenshot contents for information that should stay private.
2. Commit the reviewed source. Use a clean Git worktree on disk-backed Linux storage under a path without a personal account name. Some tool binaries retain build paths in diagnostic strings.
3. On x86-64 Linux run the host tests, clean build, and production audit.

```sh
sh scripts/test-host.sh --ui
sh scripts/build.sh --clean
sh scripts/audit-image.sh
sh scripts/package-release.sh
```

The packager checks the build’s recorded commit and checksum. It produces the compressed USB image, checksums for the compressed assets and extracted image, release notes, notices, SBOM, and corresponding-source bundle under `out/public-release/v<VERSION>/`. Each asset must be under 2 GiB. The tool works locally and does not upload anything. [GitHub release asset limits](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)

4. Boot a disposable copy in offline QEMU. Check pointer and keyboard, book creation and editing, Organizer changes, saving, reboot persistence, shutdown, the installer, and a generated large book. Inspect the unbooted image’s EFI, system, and data partitions with `python3 scripts/audit-release-image.py out/release/WriterOS-M11-x86_64-UEFI.img --host-tools out/buildroot-output/host`. On Ubuntu `debugfs` is in the `e2fsprogs` package. Add `--private-marker` with the build account or path fragment to check for private build identifiers. Read the image audit together with the production package and network audit. Use [the test plan](../TEST_PLAN.md) for hardware evidence.
5. Verify the packaged checksums from the asset directory using `sha256sum -c WriterOS-v<VERSION>-SHA256SUMS.txt`. List the corresponding-source archive and check it contains the exact WriterOS source and Buildroot archive, both Buildroot package source inventories, licence notices, compiler source, and patches. Resolve missing material before publication. [Buildroot legal-info guidance](https://buildroot.org/downloads/manual/manual.html#legal-info)
6. Create the local annotated tag with `git tag -a v<VERSION> -m "WriterOS v<VERSION>"`. Verify `git rev-parse 'v<VERSION>^{commit}'` against the build record. An existing matching tag can be reused.

## Publish after approval

These commands are for a new public GitHub repository. Run them after the author approves the source, release assets, and the target account. Replace `OWNER` with the approved GitHub account or organisation. Use an authenticated GitHub CLI session.

```sh
repository=OWNER/WriterTool
version=v11.0.0
assets="out/public-release/$version"

gh auth status
gh repo create "$repository" --public --source=. --remote=origin --push
git push origin "refs/tags/$version"
gh release create "$version" "$assets"/* --repo "$repository" --verify-tag --draft \
  --title "WriterOS $version" --notes-file "$assets/WriterOS-$version-release-notes.md"
```

Review the draft release in GitHub and check the README link, download files, checksum, and corresponding-source availability. When the author authorises publication of the reviewed draft:

```sh
gh release edit "$version" --repo "$repository" --draft=false
```

Use an existing approved remote instead of `gh repo create` when publishing into an existing repository. [GitHub CLI release creation](https://cli.github.com/manual/gh_release_create)
