# Instructions for Codex agents

These instructions guide work on WriterTool, the source repository for WriterOS.

## Working in this checkout

- Develop and test in this checkout. Follow the [development guide](docs/developing.md) for branches and pull requests.
- Keep private manuscripts, credentials, and local notes out of commits. Publish changes when requested and follow the [release process](docs/release-process.md) for tagged images and release assets.

## Current baseline and scope

WriterOS v11.0.0 is the public baseline. It is an offline writing appliance with a book library, Organizer, plain-text editor, search and replace, snapshots, a Pomodoro timer, and a separate Linux command shell. The open book can be exported as Markdown, HTML, Word (`.docx`), or ZIP. Boot from USB remains the default, with an explicit option to install to an internal drive.

- Follow the current user request and use the implementation to verify existing behavior. See [current architecture](docs/architecture.md), [file formats](docs/file-formats.md), [user guide](docs/user-guide.md), [changelog](CHANGELOG.md), and [v11.0.0 release notes](docs/releases/v11.0.0.md).
- Treat `MILESTONE_01.md`, `REQUIREMENTS.md`, the root `ARCHITECTURE.md`, and `docs/UI_SPEC.md` as historical when they describe the initial implementation. Use `ROADMAP.md` for planning and implement only the requested scope.
- Before editing, inspect the affected files and the applicable workspace or checkout status. Preserve existing user changes. Report material conflicts or compatibility risks before changing behavior outside the request.

## Architecture and data invariants

- Build for x86-64 with 64-bit UEFI using the checked-in `buildroot-external/` tree. The v11.0.0 pins are Buildroot 2025.02.20, Linux 6.12.120, and LVGL 9.6.0. Read `versions.lock` and the defconfigs for the actual pins when building later versions. Apply changes through the external tree and its patches.
- Keep the GUI native C17 with LVGL and direct DRM/KMS. The UI thread owns LVGL. The model owns the book tree, and background work communicates with the UI through application interfaces. Keep the production image free of desktop sessions, display servers, and browser engines.
- Keep BusyBox init and eudev for startup. Bash, Python 3, GNU and upstream CLI tools are intentional parts of the production image. Python also supports Word and ZIP export. Preserve the unprivileged shell's separate virtual terminal and restore display, input, and editing state when returning to WriterOS.
- Keep WriterOS offline. Preserve local Unix-domain sockets and device discovery while keeping IPv4, IPv6, network interfaces and services, telemetry, and update clients out of the production image.
- Store books on the Windows-readable NTFS volume mounted at `/data`. The current layout is `/data/Books/<book>/book.json`, UTF-8 page files in `pages/`, and snapshots in `Snapshots/`. Global preferences and the last-open book live in `/data/settings.json`. Preserve the on-disk format and existing books when changing related features unless the user explicitly requests a format change.
- Preserve the section → chapter → page hierarchy, stable UUIDv4 identities, and JSON array ordering. Derive display numbering from tree order. Validate both the schema and the model's semantic rules.
- Use the existing safe-save and recovery paths. For atomic saves, write a temporary file in the destination directory, flush and `fsync` it, rename it atomically, and `fsync` the directory. Preserve recovery data and the checks for externally edited manuscripts.

## Repository and generated files

- Track source, configurations, recipes, patches, overlays, schemas, tests, scripts, and documentation. Keep downloaded source, dependency caches, toolchains, build outputs, disk images, OVMF variable copies, test logs, and IDE metadata out of Git.
- Put generated content under `out/` or another ignored directory. Use the included sample book and generated BigTestBook for testing. Keep edits small and preserve unrelated formatting.

## Build and test

- Follow the [build guide](docs/building.md). Build in Linux or Ubuntu on WSL2. Keep the Buildroot source, output, and download and compiler caches on the Linux filesystem. Keep ccache enabled. Use the production defconfig for release images.
- Match the build to the change. After an initial Buildroot build, use `sh scripts/build.sh --app-only` for an application compile check or `sh scripts/build.sh --app` to rebuild the app and regenerate an image. Use `sh scripts/build.sh --clean` for dependency and kernel changes or release verification.
- Run the relevant checks in [TEST_PLAN.md](TEST_PLAN.md). Use `sh scripts/test-host.sh` for core, persistence, and schema checks and `sh scripts/test-host.sh --ui` for the LVGL framebuffer suite. Keep warnings as errors for WriterOS-owned host code and run sanitizers where supported. Use `sh scripts/audit-image.sh` when validating a production image.
- For boot, hardware integration, or release changes, test a disposable image with the included QEMU/OVMF runners and `-nic none`. Cover the affected workflows. Release validation includes USB boot, virtual internal installation, input, book editing and Organizer changes, save and reboot persistence, export, shutdown, and a generated large book.
- Use the [ThinkPad 11e checklist](docs/MILESTONE_11.md#thinkpad-11e-checklist) for the v11 hardware and Microsoft Word checks. Report QEMU, physical hardware, and desktop Word results separately. Record which image and hardware were actually tested. Support visual claims with a screenshot or a direct observation.

## Safety

- Never invoke `dd` on the host, write or partition a physical storage device, run USB imaging or firmware update tools, or change host boot entries. Exercise the internal installer only against disposable virtual disks in QEMU.
- Keep both QEMU runners restricted to regular image files under the repository output directory. Keep QEMU networking disabled.
- Do not use `sudo` automatically. List missing packages for the user instead.
- Do not weaken host security controls or firmware configuration.

## Completion report

State what changed, the checks run and their results, and any blockers or checks still pending. For an image or release, include the source revision, version and pins, exact artifact paths, image size and SHA-256, and boot time when measured. Identify any physical hardware testing explicitly.
