# WriterOS Milestone 2

## Using the editor

- Select a page in the Organizer, then press **Enter** or click inside the editor. **Escape** returns focus to the selected Organizer row. **Tab** moves between controls.
- **Shift+Arrow**, **Shift+Home** and **Shift+End** extend a selection. **Ctrl+A/C/X/V** select all, copy, cut and paste. The clipboard stays in the current WriterOS session.
- **Ctrl+Shift+U** opens a hexadecimal Unicode entry field. For example, enter `00E9` and press **Enter** to insert é. The keyboard layout is US. The built-in editor font supports Latin, Greek, Cyrillic and common punctuation. Other glyphs can appear as placeholders while the page stores their UTF-8 values.
- **F4** switches between editing and the simple preview. The preview displays basic headings, list items and quotes as readable text. The editor counts whitespace-delimited words and Unicode characters.
- **Ctrl+Z** and **Ctrl+Y** undo and redo changes to the open page when the editor has focus. With Organizer focus the shortcuts apply to the book structure. Page history is kept while the page is open. Each history holds up to twelve changes or groups of typing.

## Working with the Organizer

- **Ctrl+Shift+S** adds a section. From a page inside a chapter it places the section next to the chapter, inside the same parent. Use **Structure → Add top-level section** to place a new section at the book root. Chapters accept pages. Sections can contain sections, chapters and pages.
- **Ctrl+M** marks the selected item. Select a destination section or chapter and press **Ctrl+M** again to move it. **Structure → Move marked item to book root** moves it to the top level. Moves keep UUIDs and content file paths. Destination rules prevent cycles and enforce the book’s depth limit.
- **Ctrl+S** saves pending book structure and the open page. Structure remains an explicit save so undo and reload retain the Milestone 1 behavior.
- **View → Check page files** counts unused files and referenced pages without a Markdown file. Untouched and Milestone 1 pages can have no file and open as blank. Deleting a Organizer item leaves its content on disk for recovery and undo.

## Storage and shutdown

The book uses the existing JSON schema. Page content is stored as UTF-8 Markdown under `/data/pages/`, up to 64 KiB per page. While editing, WriterOS writes a draft after a short pause and periodically during sustained typing. It commits the page approximately 1.4 seconds after typing stops. Both writes use a same-directory temporary file, file sync, atomic replacement and directory sync. If a shutdown interrupts a save, reopening a page with a different durable draft displays the recovered text. **Ctrl+S** commits it.

The system partition mounts read-only. WriterOS mounts the data partition from the disk that supplied the system partition. **File → Exit** or **Ctrl+Q** flushes the open page and requests an orderly poweroff. WriterOS prompts if pending structure changes or a failed page save could be lost.

Revision 2 checks the filesystem flush and reads back the book or page before showing a successful save. If a recovery draft write fails, WriterOS still attempts the atomic Markdown save and identifies the failed operation in the status bar. A page save failure leaves the text open for retry. An explicit save attempts the book and page independently.

Use a separate USB drive for this release or back up the previous drive’s `book.json` and `pages` before reimaging. The disk image is a complete replacement and starts with a new data partition. Milestone 1 book JSON remains compatible.

The image can be tested on Windows from a disposable copy with `scripts/run-qemu.ps1 -Image <copy-below-out> -UsbBoot`. The runner uses the bundled QEMU EDK II firmware and disables guest networking. The image build and host tests run in Ubuntu WSL2 from a Linux filesystem.

## Verification

The Windows host runs QEMU 11.1.0 with EDK II and `-nic none`. The release build uses Ubuntu 26.04.1 in WSL2, Buildroot 2025.02.20 and its GCC 13.4.0 toolchain. Target versions and source hashes are in [versions.lock](../versions.lock).

The revision 2 raw GPT disk image is `out/release/WriterOS-M2-r2-x86_64-UEFI.img`, 739,266,560 bytes. Its SHA-256 is `f25625debb6acc547e8ba687fc1f590b1d34078ad3289c36571bd29aa9fa5e75`. The original Milestone 2 image is `out/release/WriterOS-M2-x86_64-UEFI.img`, SHA-256 `ea34fe9b3eb06b3bf21ea3322893680e977c9b44d63e9d704e40596842078b03`. The Milestone 1 image remains available separately.

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. AddressSanitizer, UndefinedBehaviorSanitizer, 20,258 core assertions and JSON Schema checks passed. |
| `ctest --test-dir out/host-build -C Debug --output-on-failure` | Exit 0. Both Windows test targets passed, including 20,237 core assertions and offscreen UI checks at four screen sizes. |
| `sh scripts/audit-image.sh` | Exit 0. The production packages and dynamic linkage exclude network services and desktop frameworks. |
| Repeated `sh scripts/build.sh` | Exit 0. Both release generations produced the same complete disk image checksum. The settings from `make savedefconfig` resolve to the same complete configuration. |
| Independent clean build | Exit 0. Built the original Milestone 2 app and pinned toolchain in a new WSL directory. The clean job started before the root filesystem’s fixed directory hash seed was added, so that job’s disk image had a different checksum. |
| Revision 2 build and USB retest | Exit 0 for the Linux and Windows host tests, both Buildroot staging builds and the production audit. The Windows regression test injected a draft rename failure and verified that the page still saved. QEMU booted from emulated USB, saved both the page and book, powered off and restored both on cold boot. The independent build matched the release’s kernel, EFI and data partitions. Its root filesystem differed in several udev and libinput tool binaries, so the complete checksums differed. |
| QEMU USB storage and pointer | The virtual USB pointer selected the correct page. The editor displayed Unicode, applied local clipboard and undo commands, and switched to preview. Organizer edits and page bytes persisted after poweroff and cold boot. |
| QEMU relative pointer, wheel and warm reset | Relative PS/2 mouse movement and editor wheel scrolling were observed. A saved page survived a warm reset. |
| QEMU interrupted page save | A VM stop between the draft write and final page commit recovered the draft. Explicit Save committed the text. |
| QEMU full partition | The shell reported the full partition, retained the unsaved state, and preserved the existing book byte for byte. |
| QEMU write-protected disk | The existing book was browsable, Save was disabled, and the disk image remained byte for byte unchanged through shutdown. |
| QEMU simulated ext4 journal write failure | The kernel reported an aborted journal and remounted data read-only. WriterOS showed the I/O error, preserved the previous book byte for byte and powered off after the user confirmed Exit. |
| QEMU corrupt book | The recovery dialog offered and loaded the last-known-good backup. |
| QEMU repeated use | USB keyboard hotplug and removal, 500 Organizer navigation actions, 100 mutation/save cycles, and 60 seconds idle completed. |
| QEMU idle soak | The shell remained responsive after 30 minutes idle and then powered off cleanly. This run used the build immediately before the wheel-scrolling fix. |
| GPT and ext4 | The inspected disk had valid primary and backup GPT headers. `e2fsck -fn` passed on the data partitions after normal shutdown and after draft recovery. |

In the final emulated USB test, the shell initialized 19.11 seconds after GRUB selected WriterOS. In the virtual disk test, it initialized 16.93 seconds after GRUB and 16.34 seconds after a warm reset. The host was also running the clean build. The display used `virtio-vga` DRM at 1280×720. The observed guest included a USB tablet, a USB keyboard and a relative PS/2 mouse. Orderly shutdown took approximately three seconds after the Exit command.

The user confirmed that saves persisted on the other laptop after switching to a different USB drive and ejecting it properly. This test changed both the drive and the ejection procedure. The ThinkPad 11e still requires hardware validation.
