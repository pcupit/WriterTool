# WriterOS Milestone 7

## Books and snapshots

**Book → Close Book** opens the book list. **Book → Create**, **Open**, and **Rename** work from that list. On the first writable boot, **BigTestBook** is added as an ordinary book. In Windows, open the **WriterOS Data** volume and look in `Books`. Each book has a title-based folder containing its `book.json`, `pages`, and any `Snapshots`. WriterOS substitutes underscores for unsupported filename characters and gives a new book a numbered folder suffix if its name is already in use. The book title remains as entered. Milestone 7 uses a fresh library layout.

**File → Save snapshot** saves the current book's contents. In **File → Version history**, select a snapshot and confirm **Restore snapshot** to replace the open book's structure and text. **Cancel** leaves the open book as it is. Restore publishes the snapshot through a single manifest save and keeps the previous saved version available to the existing recovery mechanism.

## Editing and navigation

- Drag the wider scrollbar thumb in the editor, Organizer, or book list. Its size shows how much content is visible. Clicking above or below it scrolls by one viewport.
- **Home** and **End** move the editor caret to the start or end of its current line. **Page Up** and **Page Down** move it by about one screen. Held typing and navigation keys repeat.
- **Ctrl+F** defaults to **Find in Page** while editing. Choose **Find in Book** to search all page text and headings.
- **Scroll to Top** and **Scroll to Bottom** move the Organizer selection to the first or last book item. The last item's branch opens if needed. Right-click a section or chapter for **Edit summary**.
- If a chapter is selected, **Add Section** inserts a new top-level section immediately above the section containing that chapter.

## USB boot and internal installation

Use `out/release/WriterOS-M7-Installer-x86_64-UEFI.img` for both options. At the startup menu, **Try WriterOS from USB** starts automatically after five seconds. Books and changes go to the USB's **WriterOS Data** partition. **WriterOS Recovery (read-only)** opens the library without writing to it.

For the dedicated ThinkPad 11e, choose **Install WriterOS on the internal drive** with the arrow keys and Enter. The installer lists eligible internal drives with their names and sizes. Enter the name of the intended drive, then type `ERASE` followed by a space and that drive name to confirm. **This replaces the existing operating system and all partitions on the selected drive.** Press Enter on an empty prompt to cancel.

After **Installation complete**, press Enter to shut down. Remove the USB and turn the laptop back on. If the installer reports that it could not register the UEFI boot entry, select the internal drive from the firmware boot menu. The installation starts with a fresh book library on the internal drive. Books saved while testing from USB stay on the USB.

## Run in QEMU on Windows

```powershell
Copy-Item .\out\release\WriterOS-M7-Installer-x86_64-UEFI.img .\out\writeros-m7-qemu.img
.\scripts\run-qemu.ps1 .\out\writeros-m7-qemu.img -UsbBoot
```

Reuse the test copy to keep books across boots. To test installation, add `-InstallTarget` with the path to a separate disposable raw image file of at least 1 GiB under `out/`. After installation, pass that file as the only image to boot it without the emulated USB.

## Release verification

WriterOS 7.0.0 uses Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, and PCRE2 10.49. [Source pins and archive hashes](../versions.lock)

The original Milestone 7 x86_64 UEFI image is `out/release/WriterOS-M7-x86_64-UEFI.img`, 739,266,560 bytes (705 MiB). SHA-256 is `4c4a963405ccb5f84965f78401d692ecad30bf3724308aebbb8adbfd1f91e244`. The table below records tests on that image.

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. Linux ASan and UBSan tests passed, including section insertion, failed snapshot writes, and restored text. The schema and BigTestBook content checks passed. |
| Windows MSVC and `ctest --test-dir out/host-build -C Debug --output-on-failure` | Exit 0. The core and framebuffer suites passed, including the chapter context menu from a focused editor. |
| `sh scripts/build.sh` and `sh scripts/audit-image.sh` | Exit 0. The release reused the pinned Ubuntu WSL2 toolchain. Production linkage and the offline configuration passed inspection. Both GPT copies had valid checksums. |
| Native Windows QEMU 11.1.0, OVMF USB, `-nic none` | The final image reached initialized input in 11.88 seconds on a fresh boot and 9.51 seconds with an existing book. Mouse drags moved the editor, Organizer, and book-list thumbs in both directions. Verified the chapter summary, section insertion, Organizer jumps, saved book folders, in-place snapshot restore, and caret visibility when a long page reopened. |
| ThinkPad 11e | On 11 December 2026, the owner reported that all checks in the Milestone 7 hands-on checklist passed. [Checklist and result](../TEST_PLAN.md#thinkpad-11e-hands-on-checklist) |

### Installer image verification

`out/release/WriterOS-M7-Installer-x86_64-UEFI.img` is 739,266,560 bytes. Its SHA-256 is `399a2a9a9e2e17f2da8301f45e34f963e7c7f5fff19562a11eb6b6c9dba7ba2c`. The accompanying `.build.txt` records the image component hashes and source pins.

- The WSL2 Buildroot build reused the pinned toolchain. `sh scripts/build.sh`, `sh scripts/audit-image.sh`, and `sh scripts/test-host.sh` exited 0 on the WSL-native filesystem. The Windows core and framebuffer tests also passed under CTest.
- In Windows QEMU 11.1.0 with OVMF and `-nic none`, USB boot timed out to the normal library and reached initialized input in 10.38 seconds from the GRUB boot message. USB boot and cancellation preserved the emulated internal drive byte for byte. The confirmed installation replaced the test disk's old partition table, preserved the source USB, created a UEFI boot entry, and booted with the USB detached. Both copies of the installed GPT passed checksum checks.
- With the USB detached and fresh OVMF variables, WriterOS reopened the saved test book after a cold boot. With both drives attached, the USB default opened its own library and left the installed disk unchanged. The recovery option opened the USB library read-only and preserved both disk images byte for byte.
- On 12 December 2026, the owner reported a successful installation on the ThinkPad 11e. [Installer acceptance checks](../TEST_PLAN.md#milestone-7-internal-drive-installer)
