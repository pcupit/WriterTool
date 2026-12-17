# Instructions for Codex agents

## Mission

Implement WriterOS Milestone 1 exactly as described by the repository specifications. Produce a small, reproducible x86_64 UEFI Buildroot image that boots directly to the WriterOS graphical shell.

The documents are authoritative in this order when they conflict:

1. explicit instructions in the current user request;
2. `AGENTS.md`;
3. `REQUIREMENTS.md` and `MILESTONE_01.md`;
4. `ARCHITECTURE.md` and `docs/UI_SPEC.md`;
5. `ROADMAP.md`.

Stop and report a conflict instead of quietly choosing a different product direction.

## Before changing anything

1. Inspect the complete repository, including hidden files and version-control status.
2. Preserve all existing work. Never delete, reset, overwrite, or mass-format unrelated files without explicit confirmation.
3. If pre-existing implementation conflicts with this fresh architecture, describe the conflict and propose a reversible archive or migration; do not perform it without approval.
4. Read every specification file in this package before implementation.
5. Record the detected build host and the available QEMU/OVMF paths. Do not assume Windows commands can build Buildroot directly.

## Non-negotiable design constraints

- Use a Buildroot `br2-external` tree; do not modify a downloaded Buildroot source tree.
- The target application is native C17 using LVGL 9.6.x and direct DRM/KMS.
- Do not add Electron, a browser engine, Python, Qt, GTK, SDL, X11, Wayland, or a desktop/compositor to the production image.
- BusyBox provides init/base tools. systemd is not permitted.
- The production configuration contains no network interface configuration, network services, SSH, remote telemetry, or update client. Prefer a kernel with the network stack disabled if Buildroot dependencies permit it.
- The UI thread is the only code that calls LVGL. Input and persistence code communicate through explicit application interfaces.
- The model owns the book structure; LVGL objects are a rendered view and never the source of truth.
- Every node ID is a UUIDv4 generated once and preserved across rename, reorder, save, and reload.
- Child order is the JSON array order. Do not add a second order field.
- Pages have no children. Only `section` and `chapter` nodes may contain child nodes.
- Safe saves must use a temporary file in the destination directory, `fsync`, atomic rename, and directory `fsync`; never write the primary JSON in place.

## Scope discipline

Milestone 1 includes Organizer add, rename, same-parent move-up/move-down, confirmed recursive delete, explicit save, and reload. It does not include document text editing, rich text, Markdown rendering, drag-and-drop, cross-parent moves, tabs, search, spellcheck, project selection, cloud sync, or auto-update.

If a required feature threatens the bootable vertical slice, implement the simplest correct keyboard/menu interaction described in `docs/UI_SPEC.md`. Do not substitute a more ambitious framework.

## Repository and generated files

- Commit source, Buildroot defconfigs, kernel/BusyBox configs, package recipes, rootfs overlay, schemas, tests, scripts, and documentation.
- Do not commit the Buildroot source checkout, download cache, toolchain, build output, disk images, OVMF variable copies, test logs, or IDE metadata.
- Put generated content beneath `out/` or another ignored directory.
- Keep the sample book at `sample/book.json`; install a copy to `/usr/share/writeros/sample-book.json` and seed `/data/book.json` only when absent.
- Use `apply_patch` or small, reviewable edits. Keep unrelated formatting untouched.

## Required implementation checkpoints

1. Host model/schema tests pass before UI wiring.
2. Host persistence failure/recovery tests pass before target integration.
3. Host UI preview may use SDL only as a development target; production linkage must prove SDL absent.
4. A clean Buildroot build succeeds from the pinned source.
5. QEMU/OVMF boots with `-nic none` and reaches the shell.
6. Pointer, keyboard, menu, tree mutations, save, reboot, and reload are exercised in QEMU.
7. Production image inspection shows no desktop or networking packages/services.
8. Hardware results are reported as untested until run on the named ThinkPad 11e.

## Testing and evidence

Run the checks in `TEST_PLAN.md`. Report commands, exit status, key versions, image path/size, boot time, and any skipped test with a reason. A visual claim needs a screenshot or an explicit manual observation. Do not claim hardware validation from QEMU results.

Treat compiler warnings as errors for WriterOS-owned code in CI/host tests. Run sanitizers for host unit tests when supported. Validate both the schema and application semantic rules.

## Safety

- Never invoke `dd`, raw-device writes, partitioning tools on physical devices, USB imaging tools, firmware update tools, or host boot-entry changes.
- `scripts/run-qemu.sh` must accept only a regular image file below the repository output directory and reject block devices.
- Do not use `sudo` automatically. List missing packages for the user instead.
- Do not enable QEMU networking.
- Do not weaken host security controls or firmware configuration.

## Completion report

At handoff, state:

- what was created or changed;
- what tests passed, failed, or were not run;
- exact output image names and locations;
- source/version pins and hashes;
- remaining assumptions or blockers;
- whether ThinkPad 11e hardware was actually tested.
