# Changelog

## 15.1.2

- Enlarge the splash panel and wordmark, keep the vine inside the panel, and smooth and curve the stem. The animation finishes flowering within the configured duration, 10 seconds by default.
- Move **Interface colours** to **View** and add RGB sliders, named setups, and restore controls for the built-in setups. Lighten the default green accent.
- Explain first-time sign-in and file-sharing credentials in a centred password setup dialog.

## 15.1.1

- Grow a different flowering vine across the startup screen on each launch. The animation lasts about 15 seconds.
- Backport the UEFI utility fix for activating an existing low-numbered boot entry. Reuse the installed drive’s WriterOS entry and consolidate duplicates for its EFI partition.
- Add `REPAIR <drive>` to the USB installer for an existing WriterOS installation. It verifies the internal boot files and repairs the firmware entry without formatting the drive.
- Report firmware registration separately from writing the installation files. Keep FAT formatter diagnostics available for failures.
- Reread and verify the new partition table before writing installation files on an existing disk.

## 15.1.0

### Added

- Edit menu, Organizer, and page editor colours from **Tools → Interface colours**, with presets and saved custom colours.
- Apply common Markdown tags from the page heading or the editor’s context menu. Formatting uses the existing text undo and redo history.

### Changed

- Whole-book Markdown puts the page details just above each editable page and the book metadata at the end. Plain paragraphs wrap near 76 columns with Windows line endings. WriterOS still imports earlier WriterOS Markdown exports.

## 15.0.1

- Join an existing WPA2 or WPA3 Personal Wi-Fi network from Tools and automatically reconnect after sign-in.
- Bring up Ethernet on an internal installation and share books over either LAN connection.
- Show Ethernet and Wi-Fi status in the menu bar.
- Reuse the target’s EFI identity on reinstall and consolidate duplicate firmware entries for that path.

## 15.0.0

### Added

- Local password setup and sign-in on each boot drive.
- On-demand wired sharing from internal storage, with read-only Books and Exports and writable Incoming.
- Whole-book import of WriterOS JSON, Markdown, and ZIP.
- A two-command release workflow that builds a local candidate and then uploads it to a GitHub draft.

### Changed

- Store complete books and new snapshots in a single JSON file. Older books retain a migration backup.
- Add Organizer metadata and page markers to whole-book Markdown. ZIP exports contain the current `book.json`.

### Removed

- Wi-Fi hotspot and browser-based Book Sharing.

## 14.0.3

### Fixed

- Check hotspot readiness through a client socket in writable runtime storage and display the Wi-Fi service's error when startup fails.

## 14.0.2

### Fixed

- Include the `modprobe` tool the kernel needs to load Intel Wi-Fi's companion driver after loading the firmware.

## 14.0.1

### Fixed

- Include Intel Wireless-AC 9260 firmware for Book Sharing on ThinkPad 11e units with PCI device `8086:2526`.

## 14.0.0

### Added

- On-demand Book Sharing over a local Wi-Fi hotspot, with browser downloads in Word, Markdown, HTML, and ZIP.
- WriterOS ZIP uploads import a separate book with its Organizer, page text, and snapshots. [Milestone 14 requirements and checks](docs/MILESTONE_14.md)

## 13.0.0

### Added

- A toolbar below the menus with rounded, labeled **Navigation** and **Pomodoro** groups.
- Per-requirement references linking the [Milestone 13 specification](docs/MILESTONE_13.md), implementation, and tests.

### Changed

- **Prev**, **Next**, and **Curr** moved to the toolbar. The Pomodoro menu and its shortcuts share the timer with the toolbar buttons.
- Menu shortcuts use a common right-aligned column. The Windows QEMU window starts at 1680 × 1050.

### Removed

- The Organizer's **Mark item to move** and **Move marked item here** commands and **Ctrl+M** shortcut. Use **Cut** and **Paste** for those moves.

## 12.0.0

### Added

- Per-book Organizer visit history with **Prev**, **Next**, and **Curr**. The Organizer shows edited page names and their parent chapters and sections in green.
- Double-click word selection and book-wide text undo and redo. Visit history, highlights, and text history last until Linux reboots.

### Changed

- **Close Book** moved to **File**, and the top menus were reordered. The Organizer context menu now has **Cut**, **Copy**, and **Paste**.

## 11.0.0

### Added

- Word `.docx` export with section, chapter, and page headings.
- GNU command-line tools, Vim, Info-ZIP, and procps-ng in the offline shell.
- Public documentation for installation, writing, building, storage, hardware, and releases.

### Changed

- The open book’s **File** menu offers Markdown, HTML, Word, and ZIP through the same destination chooser. It prefers a separate USB drive and offers internal storage.
- ZIP export operates on the open book. Each format creates a numbered file by default or replaces a chosen existing export after confirmation.

### Known issues

- Physical hardware coverage is limited. The ThinkPad 11e was tested with earlier images and has a checklist for this release.
- The image uses unsigned 64-bit UEFI boot. Legacy BIOS is unsupported.
- Font glyph coverage varies. The document data is stored as UTF-8 plain text.

Earlier work remains recorded in the [milestone notes](docs/MILESTONE_10.md) and [roadmap](ROADMAP.md).
