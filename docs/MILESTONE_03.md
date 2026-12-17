# WriterOS Milestone 3

## Projects and Organizer

Use **File → Book projects** or **Ctrl+O** to open a named book, create a blank book, or create a book with a starter section, chapter and page. The active name appears beside the save status at the top right. **Save current** or **Ctrl+S** saves the Organizer and open page. Text also autosaves. On a clean restart WriterOS reopens the last selected book. Project switching offers to save or discard pending changes, or cancel the switch.

**Add Section** always creates a section at the book root. A section accepts chapters, and a chapter accepts pages. Select the intended container or an item within it when adding a chapter or page. **Ctrl+M** marks a chapter or page to move. Select an eligible parent and press **Ctrl+M** again. Move Up and Move Down reorder siblings. The schema and application validate these rules on import and reload.

Projects use book format version 2 and start with a fresh library. Milestone 1 and 2 development images retain their original project format.

## Exports, search and versions

- **Export as Markdown** and **Export as HTML** write one UTF-8 file per export. A file contains the book title and all sections, chapters and pages in Organizer order. Section, chapter and page numbers each run consecutively across the book. Each page ends with a `Page N` footer. HTML preserves the authored page text and line breaks in a standalone document. Markdown retains the source Markdown. The destination defaults to the `exports` directory, with the project name in the filename.
- **Ctrl+F** searches Organizer titles and page text. Select a result to open it. Search folds ASCII letter case and matches other UTF-8 characters as written.
- **Save snapshot** copies the current book and its referenced pages into `snapshots`. In **Version history**, open a snapshot as a separate editable project.
- **Back up project** copies the book manifest and referenced pages to a chosen mounted directory, by default `/data/backups`. Restore it by using **Import project** and selecting the copy's `book.json`. Use **Structure → Import Markdown page** to add one UTF-8 Markdown file to a chapter. Export and backup destinations accept paths on already-mounted filesystems.
- **Archive current** keeps the files and lists the project as archived. Open it from the project dialog to restore it to the active list.

## Windows access to the USB

Shut down WriterOS before removing the drive. The GPT Microsoft Basic Data partition is a 256 MiB NTFS volume labelled **WriterOS Data**. It contains `projects`, `exports`, `backups` and `snapshots` as each is used. A project folder contains `book.json` and its Markdown files under `pages`. Open the project's single-file export in Windows for the complete book.

WriterOS mounts that volume with Linux's NTFS3 driver. The EFI and read-only Linux system files occupy separate partitions. File and directory sync, atomic same-filesystem replacement, draft checkpoints and verification remain part of the save procedure. If a volume cannot mount writable, WriterOS attempts a read-only mount. The image contains a blank data volume, so use a spare USB or preserve existing project files before reimaging.

## Power

**Help → Power and display** shows battery charge and status when the kernel reports a battery. It adjusts brightness when a writable backlight control is present. The power button and **Ctrl+Q** request orderly shutdown. If the book has pending changes, use **Save and shut down** to commit them first. Lid-triggered suspend needs hardware evaluation.

## Revision 3 background saves

The current USB image is `out/release/WriterOS-M3-r3-x86_64-UEFI.img`, 739,266,560 bytes. Its SHA-256 is `d0f00a40f61b01f80ad1dd59afecdc3ef4b9b4983e8825433b14c05bc86d30bb`. WriterOS 3.0.2 uses the same [pinned external sources](../versions.lock) and book format version 2. Use a spare USB or copy existing project files off the drive before writing the image.

Automatic recovery checkpoints and page saves run on an I/O worker. The UI thread still owns LVGL and all editor state. Each automatic write uses a copy of the text. Completing an older write leaves newer edits marked unsaved. Explicit saves and transitions such as page changes and shutdown wait for pending writes when required. The same atomic replacement, sync, and read-back steps apply.

The Windows host framebuffer test blocked a write at file sync, entered more text, verified the older write left newer edits unsaved, then flushed and verified the latest text. Linux ASan, UBSan, schema checks, the WSL Buildroot build and the offline production audit passed. Windows QEMU 11.1.0 booted the actual USB image, replayed the revision 2 keyboard regression, and saved all 148 characters. GRUB to initialized input took 9.11 seconds in that run. Physical typing and USB latency remain to be retested.

In a separate forced-stop test, the automatic checkpoint contained the exact text before reboot. After boot, WriterOS recovered the draft, saved it to the page file, and powered off with `/data` unmounted. Read-back of the page file matched the original input.

With QEMU USB writes capped at two I/O operations per second, six newly typed characters stayed off the screen throughout a 2.2-second observation window in revision 2. The same raw key sequence appeared within 0.41 seconds in revision 3, including the time spent sending the keystrokes. Revision 3 saved the exact text on the NTFS partition. This was an artificial storage delay on disposable images.

## Revision 2 keyboard fix

The revision 2 USB image is `out/release/WriterOS-M3-r2-x86_64-UEFI.img`, 739,266,560 bytes. Its SHA-256 is `6f535812656381d2e3b87fa53ffe192db01ba08fdcf547bb2af6849737540369`.

When a second key went down before the first was released, WriterOS could pass both presses to an LVGL keypad that tracks one held key. Revision 2 releases the previous key in LVGL before forwarding the next press. A late physical release for the previous key leaves the current key active. Modifier keys and WriterOS shortcuts still use the original physical events.

On Windows QEMU 11.1.0, the original image saved 119 of 148 expected characters in a sequence of overlapping key presses. Revision 2 saved all 148, including shifted punctuation and a newline. The page reopened after a cold boot and the saved text matched byte for byte. GRUB to initialized input took 8.77 seconds on the typing run and 7.24 seconds on the cold reopen. A separate USB boot exercised project creation, Organizer changes, search, both export dialogs, snapshots and clean shutdown. The WSL Buildroot build, production audit, Linux sanitizer and schema tests, and Windows host tests all exited 0. Check the two physical keyboards again with revision 2. The QEMU evidence is under `out/test-evidence/m3-keyboard-*`.

## Original release verification

The USB image is `out/release/WriterOS-M3-x86_64-UEFI.img`, 739,266,560 bytes. Its SHA-256 is `88a216c302c5266ef9a1856f427ba73ad33d38154d8bb52303198cf44da073b4`. The source versions and archive checksums are in [versions.lock](../versions.lock).

Ubuntu 26.04.1 on WSL2 built the image with Buildroot 2025.02.20 and its GCC 13.4.0 toolchain. Windows QEMU 11.1.0 used `C:\Program Files\qemu\qemu-system-x86_64.exe` and its `share\edk2-x86_64-code.fd` and `share\edk2-i386-vars.fd` firmware files.

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. ASan, UBSan, 20,274 assertions and Draft 2020-12 schema validation passed. |
| Windows CMake and CTest | Exit 0. Host unit and LVGL framebuffer tests passed at four display sizes. |
| `sh scripts/build.sh` and `sh scripts/audit-image.sh` | Exit 0. Two runs in the release build stage produced the same image checksum. The audit passed for production linkage and absence of desktop and network packages. |
| Independent clean build | Build, image audit and QEMU USB boot exited 0. GRUB to initialized input took 8.95 seconds and orderly shutdown took 2.51 seconds. The kernel, EFI partition, NTFS partition and WriterOS executable matched the release byte for byte. The Linux root filesystem differed, including several input utilities, so the independent image SHA-256 was `a0ffbfb682c95f574ba56818d7778e0306f4c6b6f4038aadd22adc8bc0458e28`. |
| QEMU USB boot and cold reopen | Exit 0 with no guest NIC. GRUB to initialized input took 13.29 seconds on the first boot and 10.28 seconds on the second. The active project, both sections, and their page text survived shutdown and reboot. |
| Project dialog and exports | Exercised QEMU's USB tablet and keyboard through project creation, project switching, pending-change prompts, search, history and backup. Tested orderly ACPI power-button shutdown. Read both exports back from the raw image and checked Organizer order and page footers. |
| Project restore and import | Restored a snapshot as a separate project, renamed it, and imported a Markdown page. Archived and reopened it while it was still active. Read the renamed book, imported page and cleared archive flag from the saved NTFS image. |
| Interrupted autosave | Found the durable draft in the NTFS image before reboot. WriterOS restored its exact text and saved it to the canonical Markdown file. |
| Write-protected image | Opened a saved book, displayed that Save was disabled, and powered off. The virtual disk's checksum was unchanged. |
| Organizer and idle stress | Exercised USB keyboard hotplug, sent 500 Organizer navigation actions and 100 mutation/save command pairs, then verified explicit save and clean shutdown after a 60-second idle smoke test. |
| Partition inspection | Both GPT tables passed checksum validation. The data partition had Microsoft Basic Data type, NTFS 3.1, label `WriterOS Data`, and clean volume flags after shutdown. |
| Direct Windows mount | Windows rejected read-only attachment of the disposable VHD because the process lacked the required privilege. Native File Explorer access remains a hardware check. |

The named ThinkPad 11e, its battery, backlight and lid behaviour remain untested. The automated checks used virtual disks. The Milestone 3 idle smoke test ran for 60 seconds. The 30-minute soak was last run on Milestone 2.

The verification folder `out/test-evidence/` contains the build logs, QEMU screenshots, package manifests and both workshop book exports.
