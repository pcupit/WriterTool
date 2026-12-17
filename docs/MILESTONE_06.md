# WriterOS Milestone 6

Select a section to add a chapter, or select a chapter to add a page. **Add Section** always adds a top-level section. **Structure → Move to Top** and **Move to Bottom** move the selected item to either end of its sibling list. The Organizer's right-click menu offers the same commands. **Move Up** and **Move Down** can still cross into an adjacent eligible parent.

**File → Import project** and **Structure → Import Markdown page** open a folder browser. Choose a folder or file from the list, use **Up one folder**, or enter an absolute folder or file path and press **Open path**. To import BigTestBook, open `/usr/share/writeros/BigTestBook` and select `book.json`. Markdown page import requires a selected chapter.

**Search → Find in book** and **Ctrl+F** search headings and page text. **Find and Replace** matches literal text in page bodies. **Find and Replace (Regex)** uses Perl-compatible PCRE2 patterns, with `$1` or `${name}` for capture groups in replacements. An empty replacement removes the matched text. Literal replacement matches case.

**Review Matches** shows each match with its page title and surrounding text. Choose **Skip**, **Replace**, or **Done**. **Replace All** counts and validates matches before asking for confirmation. Changes save one page at a time. **Stop** ends the operation between pages and keeps the changes already saved.

The save-changes dialog fits **Cancel**, **Discard changes**, and the applicable save button at the 1024×600 minimum resolution.

## Run in QEMU on Windows

```powershell
Copy-Item .\out\release\WriterOS-M6-x86_64-UEFI.img .\out\writeros-m6-qemu.img
.\scripts\run-qemu.ps1 .\out\writeros-m6-qemu.img -UsbBoot
```

Reuse the same test copy to keep projects across boots. The release image is a whole-disk USB image. Writing it replaces the target drive's project data.

## Release verification

`out/release/WriterOS-M6-x86_64-UEFI.img` is 739,266,560 bytes (705 MiB). SHA-256 is `e46f9fd21be2030e8675780ecde0f1d780a53e92625c383577c158a6253e411f`. The image uses WriterOS 6.0.0, Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, and PCRE2 10.49. [Source pins and archive hashes](../versions.lock)

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. Linux ASan and UBSan core tests, stricter add rules, move limits, literal and regex replacement, schema, and BigTestBook counts passed. |
| Windows MSVC and `ctest --test-dir out/host-build -C Debug --output-on-failure` | Exit 0. The core and four framebuffer tests passed. All save-changes buttons fit at 1024×600, 1280×720, 1366×768, and 1920×1080. |
| `sh scripts/build.sh` and `sh scripts/audit-image.sh` | Exit 0. Reused the pinned Buildroot output in Ubuntu WSL2. Production linkage and offline configuration passed inspection, and both GPT copies had valid checksums. |
| QEMU 11.1.0, OVMF USB boot, `-nic none` | Exit 0. GRUB-to-input took 10.16 seconds on the first boot and 7.55 seconds on reboot. The guest blocked invalid Chapter and Page additions, moved a page to both ends of its chapter, reviewed a literal replacement, replaced all regex matches with capture groups, saved and closed from the keyboard, and imported both a Markdown page and the 800-page BigTestBook from folder listings. The saved files matched the expected page order and text. The replaced page reopened with the expected text after reboot. |
| ThinkPad 11e | The owner reported that WriterOS ran successfully on their laptop. The tested image revision and detailed hardware results have yet to be recorded. [Hardware validation record](../TEST_PLAN.md#7-thinkpad-11e-hardware-validation) |
