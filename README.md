# WriterOS

**Use an old laptop as a distraction free writing tool.**

This project is in part an experiment in using Codex / AI to to create a useful system, and also a cheap way to get a dedicated writing tool; this introductory text is the only part of this project that is written soley by me.

My hope is that this is a better (or at least more cost effective) tool than the dedicated hardware devices available, and is more usable from the perspective of lowering distraction than running a writing app on a full operating system. I think that many cheap second-hand laptops should be able to easily run this writing app and its linux host, I personally bought a Thinkpad 11e (~70 $AUS shipped in 2026).

The OS boots into the app at the place where you were last editing (although I think it might need some security), and starts offline without a desktop. It is possible to drop down into a bash shell if required, there is a structure editor and ways to export books in different formats and to copy to an external USB.  It can be run from USB or installed on the local hard drive.

  

[Download from WriterTool Releases](../../releases/latest) · [Installation](docs/installation.md) · [User guide](docs/user-guide.md) · [Build from source](docs/building.md)

![WriterOS with an expanded book Organizer and the first page of a fictional manuscript open in the editor](docs/screenshots/writing.png)

## What you can do

- Work on several books and organise each into sections, chapters, and pages. Reorder or move items, select several at once, and add summaries.
- Write in a plain-text editor with configurable fonts and interface colours, word counts, Markdown formatting controls, and page or book search and replace.
- Return to the saved page and caret. Use autosave, recoverable drafts, and per-book snapshots.
- Export the open book as Markdown, HTML, Word (`.docx`), or a ZIP archive. Edit WriterOS Markdown in a text editor and import it back as a book.
- Sign in locally and optionally share files over Wi-Fi or Ethernet from an internal installation. [Network file sharing](docs/user-guide.md#transfer-files-over-wi-fi-or-ethernet)
- Use a focus timer with a bell or open an offline Linux command shell.

| Writing preferences | Export the open book |
| --- | --- |
| ![View menu with font and preview controls](docs/screenshots/editor-settings.png) | ![File menu with Markdown, HTML, Word, and ZIP exports](docs/screenshots/export-menu.png) |

## Try it from USB

1. Download the `.img.xz` and checksum file from [GitHub Releases](../../releases/latest).
2. Verify the checksum and extract the `.img`. Use an image writer to write it to a spare USB drive of **1 GB or larger**. **This erases the selected USB drive.** [Step-by-step instructions](docs/installation.md)
3. Plug it into the laptop, open its one-time firmware boot menu, and choose the **UEFI** USB entry. Leave **Try WriterOS from USB** selected.
4. Create a local password when prompted. Open the sample book or create one from **Book → Create**. Save with **Ctrl+S** and shut down from **File → Shut down** before removing the USB.

The image targets **64-bit Intel or AMD PCs with 64-bit UEFI**. It uses an unsigned bootloader. USB use saves books back to the WriterOS USB. An optional internal installation erases the selected drive. Earlier builds ran on the Lenovo ThinkPad 11e. See the validation record for the current release. [Hardware and compatibility](docs/hardware-compatibility.md)

## For developers

WriterOS uses Buildroot 2025.02.20, Linux 6.12.120, and an LVGL 9.6.0 application written in C17. Build on x86-64 Linux or Ubuntu under WSL2. From a clone, after installing the prerequisites, run:

```sh
sh scripts/test-host.sh
sh scripts/build.sh --clean
sh scripts/audit-image.sh
```

[Build guide](docs/building.md) · [Local development and GitHub](docs/developing.md) · [Architecture](docs/architecture.md) · [File formats](docs/file-formats.md) · [Troubleshooting](docs/troubleshooting.md) · [Release process](docs/release-process.md)

## Project status

The first public release line is **11.0.0**, following the existing milestone versions. WriterOS is under active development and hardware coverage is limited. Keep a separate copy of important work. The [changelog](CHANGELOG.md) distinguishes shipped capabilities from the [roadmap](ROADMAP.md).

Use [GitHub Issues](../../issues) to report a defect with the WriterOS version, computer model, and steps to reproduce it. Use a sample book when attaching evidence. For development changes, see [Contributing](CONTRIBUTING.md).

WriterOS application code uses the [MIT licence](LICENSE). The Linux image bundles software, fonts, and other resources under their own terms. [Third-party notices](THIRD_PARTY_NOTICES.md)
