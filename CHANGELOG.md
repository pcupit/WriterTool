# Changelog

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
