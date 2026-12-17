# WriterOS Milestone 8

## Startup and installation

Use `out/release/WriterOS-M8-r2-x86_64-UEFI.img` for either booting or installing. The startup menu shows **Try WriterOS from USB (8.0.1)** and **Install WriterOS on the internal drive (8.0.1)**. USB testing remains the five-second default. **WriterOS Recovery** opens the USB library read-only. Keep these choices and the internal installer in future release images.

On the ThinkPad 11e, press **F12** at startup and select the USB device. Once WriterOS opens, **Help → About WriterOS** shows **WriterOS 8.0.1** and the top menu includes **Pomodoro**. [Lenovo USB boot instructions](https://support.lenovo.com/us/en/solutions/ht118361-how-to-boot-from-a-usb-drive-thinkpad)

To install, choose **Install WriterOS on the internal drive**, enter the target drive name, and type `ERASE` followed by that name to confirm. **This replaces the selected drive's existing partitions and starts a fresh library.** After installation, press Enter to shut down, remove the USB, and turn the laptop back on.

When WriterOS starts, its name appears in a centered rectangle against a dark grey background. The splash stays visible for at least 2.4 seconds as the app prepares the library. Book storage follows the drive booted.

## Organizer and editor

- **Add Page** creates a page directly under the selected chapter. WriterOS numbers pages in order as `Page c, s, b`, counting from 1 within the chapter, section, and book respectively. An editor heading such as `Chapter 1 — Arrival · Page 2, 2, 2` shows both the chapter and page number.
- Moving pages, chapters, or sections updates the numbers. Existing books acquire the same numbering when opened. Page IDs and content files are retained. The bundled example and **BigTestBook** use the new format. [BigTestBook generator](../scripts/generate-bigtestbook.py)
- Right-click an Organizer row for **Find** or **Find and Replace**. The default scope is the selected item and its descendants. Section and chapter rows also offer **Rename** and **Edit summary**. Page numbers are automatic.
- Right-click inside the page editor for the same search choices. The default scope is the open page. **Ctrl+F** also opens page search while editing.
- Check **Find in Book** to expand a scoped search to the whole book. The **Find and Replace** checkbox reveals the replacement field and enables **Review Matches** or **Replace All**. An empty replacement removes matching text. **Regular expression (Perl)** enables PCRE2 patterns. Organizer and book searches can find headings and page text. Replacements update page text.

## Pomodoro

Open **Pomodoro → Set durations** to set focus and break lengths in minutes. The defaults are 25 and 5 minutes. **F5** starts the timer, **F6** pauses or resumes it, and **F8** stops it. The countdown at the lower right alternates between focus and break until stopped. Settings apply for the running WriterOS session.

## QEMU on Windows

```powershell
.\scripts\run-qemu.ps1
```

The launcher starts a fresh USB copy of 8.0.1 when no image path is supplied. To keep the same test library across runs, pass an explicit working copy with `-UsbBoot`. For the installer path, attach a separate disposable raw file using `-InstallTarget`. [Milestone 8 acceptance checks](../TEST_PLAN.md#milestone-8-startup-editor-and-pomodoro)

## Revision 2 verification

The original Milestone 8 image shared its GPT identifiers with the Milestone 7 installer image. QEMU reproduced the older app loading when booting from the original Milestone 8 USB with that Milestone 7 disk attached. WriterOS 8.0.1 generates GPT identifiers from the release version and build variant. In the same test, the revised USB booted 8.0.1, used its own book volume, and left the Milestone 7 disk unchanged.

The revised image is 739,266,560 bytes. SHA-256 is `1bd2364dc1f538f752d5678b01a4f0366dea1efd3593641153e8d7fb75675394`. The pinned WSL2 Buildroot build, Linux sanitizer tests, Windows framebuffer tests, and production audit passed. QEMU 11.1.0 with OVMF reached initialized input 11.96 seconds after the GRUB boot message. The installer test passed cancellation, installation, boot without USB, saved-book reopening after a cold boot, and read-only recovery. [Source pins](../versions.lock)

On 12 December 2026, the owner reported that WriterOS 8.0.1 ran successfully from USB and installed successfully to the internal drive on the ThinkPad 11e. [Hardware test record](../TEST_PLAN.md#milestone-8-startup-editor-and-pomodoro)

## Original image verification

WriterOS 8.0.0 uses Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, and PCRE2 10.49. The 739,266,560-byte release image has SHA-256 `90815e9c74e86816abf6157d74cf545babd7fba70b8e965423c96ec9feb1ae52`. The accompanying `.build.txt` records image component hashes and the pinned source archives. [Source pins](../versions.lock)

- `sh scripts/test-host.sh` passed with ASan and UBSan. Schema and sample checks passed, including the 800 pages and 200,000 words in BigTestBook. Windows CTest passed the model and framebuffer suites at all four supported test resolutions.
- `sh scripts/build.sh` and `sh scripts/audit-image.sh` exited 0 on Ubuntu WSL2 using the cached pinned toolchain. The production image passed the offline and display dependency checks.
- Native Windows QEMU 11.1.0 with OVMF and `-nic none` reached initialized input 10.60 seconds after the GRUB boot message, including the splash. Verified page highlighting, branch and whole-book results, section and chapter renaming, and Pomodoro start, pause, resume, and stop. Reading the test image's NTFS files confirmed that page and chapter replacements changed only the intended pages. The framebuffer test also exercised the timer's transition from focus to break.
- The same image passed installer cancellation, installation onto a disposable SATA image, boot without the USB, and cold reboot with a saved book. USB and internal libraries stayed separate, and USB recovery preserved both images byte for byte.
