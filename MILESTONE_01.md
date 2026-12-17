# Milestone 1 — bootable graphical shell and book Organizer

## Goal

Prove a complete, useful vertical slice on QEMU/OVMF and prepare it for ThinkPad 11e validation: UEFI boot, minimal Linux, direct graphical output, mouse/keyboard input, the WriterOS shell, editable hierarchical book structure, and durable JSON save/reload.

This milestone is intentionally not a writing editor.

## Deliverables

1. Reproducible Buildroot `br2-external` project and pinned source metadata.
2. Production and development x86_64 defconfigs.
3. UEFI-bootable GPT raw image generated with `genimage`.
4. Native C17 WriterOS application and host unit tests.
5. DRM/KMS display and libinput keyboard/pointer integration.
6. Graphical menu, Organizer, placeholder detail pane, dialogs, and status line.
7. JSON load/semantic validation, basic Organizer mutations, safe save, reload, and backup recovery path.
8. Non-destructive build/test/QEMU scripts.
9. Test evidence and updated documentation.

## Implementation sequence

Each phase ends with working tests. Do not defer all integration until the end.

### Phase 0 — preserve and scaffold

- Inspect repository and version-control state; report pre-existing work.
- Add `.gitignore` for Buildroot source/downloads, `out/`, images, OVMF variable copies, logs, and IDE files.
- Create the `app/`, `buildroot-external/`, and `scripts/` layout from `ARCHITECTURE.md`.
- Record source URLs, exact versions, archive SHA-256 values, and licences in a small lock/versions file.
- Add scripts that resolve paths relative to the repository, quote them, and fail safely.

Exit check: documentation/schema fixtures validate; scripts pass shell lint where available; no generated toolchain/source is tracked.

### Phase 1 — model and persistence on the host

- Implement model allocation/destruction, UUID validation/generation, lookup, add, rename, move, recursive delete, and dirty state.
- Implement JSON parsing/serialisation with limits and semantic validation.
- Implement safe saves, `.bak`, reload, and explicit recovery.
- Add unit tests and malformed/failure fixtures before UI code.
- Provide a host CLI test utility if it materially improves failure diagnostics; do not ship it in production.

Exit check: all host tests and JSON Schema validation pass; ASan/UBSan pass where supported; fault-injected save tests leave the primary valid.

### Phase 2 — host UI shell

- Build the responsive shell from `docs/UI_SPEC.md`.
- Wire menus and keyboard focus.
- Render the Organizer from model state with selection/expand state held separately.
- Wire add, rename, move up/down, delete confirmation, save, and reload confirmation.
- A host SDL backend is allowed for this phase only and must be a separate build option with no production dependency.

Exit check: host preview demonstrates all required interactions at minimum and reference sizes; model remains correct after every command.

### Phase 3 — Buildroot and target integration

- Build the external LVGL 9.6 package/configuration and WriterOS package.
- Configure kernel, BusyBox, eudev/libinput, libdrm, cJSON, GRUB2 EFI, ext filesystems, and genimage.
- Install the sample read-only and seed `/data` only if empty.
- Launch as the restricted WriterOS user with crash backoff.
- Keep dev and production differences small and explicit.

Exit check: a clean build creates the documented image; target libraries show no accidental desktop/SDL/network linkage.

### Phase 4 — QEMU/OVMF acceptance

- Run via a checked script using `q35`, OVMF pflash, virtio block, virtio-vga, USB tablet/keyboard, serial output, and `-nic none`.
- Use a disposable copy of OVMF variables under `out/`; never alter the packaged template.
- Execute the acceptance scenario below and capture logs/screenshots.
- Audit production kernel config, package manifest, processes, listeners, and dynamic dependencies.

Exit check: all QEMU criteria pass twice, including a full reboot after save.

### Phase 5 — ThinkPad 11e validation

- Obtain exact model/generation and non-sensitive hardware inventory.
- Review kernel config for that hardware before deployment.
- The user prepares/boots media through a separate manual process; Codex does not image USB or repartition disks.
- Test panel, Intel DRM, keyboard, touchpad/mouse, power button behaviour, storage mount, boot time, idle CPU, memory, and persistence.
- Record failures without claiming hardware acceptance.

Exit check: `TEST_PLAN.md` hardware checklist is complete, or Milestone 1 is reported as QEMU-complete/hardware-pending.

## Required UI operations

Milestone 1 shall implement these simple controls; drag-and-drop is not required:

- Add Section, Add Chapter, Add Page through Structure menu and keyboard-accessible buttons/menu items.
- Rename through Structure > Rename and `F2`.
- Move within the same parent through Structure > Move Up/Down and `Ctrl+Up`/`Ctrl+Down`.
- Delete through Structure > Delete and `Delete`, always followed by confirmation.
- Save through File > Save and `Ctrl+S`.
- Reload through File > Reload; confirm when dirty.

Add-parent rules:

- with a section selected, add inside that section;
- with a chapter selected, Add Page adds inside it; Add Section/Chapter add after it under its parent when allowed;
- with a page selected, add after it under its parent when the requested type is allowed;
- with no selection, add at project root;
- invalid combinations are disabled and explained in the status line.

The implementation must document any refinement of this policy and cover it with tests.

## End-to-end acceptance scenario

Starting from a clean generated image:

1. Boot with QEMU/OVMF and `-nic none`.
2. Observe the shell within 20 seconds of GRUB selection at 1280x720.
3. Move the pointer to all corners and click each top-level menu.
4. Navigate menu and Organizer using only the keyboard; verify visible focus.
5. Expand `Part One`, select `Chapter 1 — Arrival`, then select its first page; verify the detail pane changes.
6. Add a page named `A Difficult Choice` to Chapter 1.
7. Rename it to `The Difficult Choice`.
8. Move it above its previous sibling, then below again.
9. Add a temporary section and delete it after confirming; verify Cancel also works on a separate attempt.
10. Save. Verify the dirty indicator clears and success is shown.
11. Restart the application and verify hierarchy, order, titles, and IDs are unchanged.
12. Reboot the VM and verify the same data again.
13. Trigger a controlled save failure (read-only test directory or injected fault); verify the primary remains valid and dirty state remains.
14. Boot the production image and audit that no shell/desktop/network service is present.

## Definition of done

- Every acceptance item in `REQUIREMENTS.md` and this file has evidence or an explicitly approved exception.
- Host tests, clean Buildroot build, schema checks, and two QEMU runs pass.
- WriterOS-owned C builds with warnings as errors; host sanitizers show no findings.
- No physical block device was written or modified.
- Generated image and build instructions are reproducible from a fresh clone on the documented Linux/WSL2 host.
- Documentation reflects reality, including actual versions, hashes, command paths, image size, measured boot/resource data, and known hardware gaps.

## Explicitly out of scope

- entering or editing page prose;
- Markdown/rich-text rendering, spellcheck, word count, search, export, or print;
- undo/redo, clipboard history, autosave, or snapshots;
- drag-and-drop or cross-parent reparenting;
- multiple projects or a file picker;
- sleep/resume, battery UI, brightness controls, audio, Wi-Fi, Bluetooth, cloud sync, remote access, or updates;
- Secure Boot, encryption, A/B updates, or read-only root hardening.
