# WriterOS Milestone 10

The image boots from USB by default and offers **Install WriterOS on the internal drive**. [Installation steps](MILESTONE_08.md#startup-and-installation)

## Section and chapter numbering

- Give sections and chapters automatic numbered prefixes, alongside the existing page numbering. For example, `Section 2 — Beginnings`, `Chapter 5 — Arrival`, and `Page 12 — First sight`. Show the same labels in the Organizer and the page editor heading. Unnamed items display their numbered prefix alone.
- Keep the name after the prefix editable. Derive numbers from the Organizer order and update them after structural changes that affect that order. Renaming an item or editing its text or summary leaves its number unchanged.
- Numbering starts at 1 for each item type and runs through the entire book. Chapter numbers continue across section boundaries, matching the existing book export.

## Edit menu and Organizer clipboard

- Add an **Edit** menu with **Cut**, **Copy**, and **Paste** and use **Ctrl+X**, **Ctrl+C**, and **Ctrl+V**. Menu commands and shortcuts use the active pane. In the page editor they act on text. In the Organizer they act on selected items. Disable commands when the current selection or destination cannot accept them.
- Select multiple pages, chapters, or sections with **Ctrl+click** to toggle rows or **Shift+click** to extend a range of the same type. Use **Shift+Up/Down** to extend a range by keyboard and **Ctrl+Space** to toggle the highlighted item. Pasted items keep their book order.
- Paste pages into the selected chapter and chapters into the selected section. Paste sections immediately after the selected section at the top level. Reject destinations that break the hierarchy and leave the book intact when a paste is rejected.
- Cut moves the selected items on a successful paste, preserving their IDs. Copy creates independent copies with new IDs for the copied items and their children. Both operations carry the editable names, summaries, page text, and descendants. Update the numbering and autosave after a successful paste.

## Rename from the book list

- When the book library is visible, right-clicking a book row opens a context menu with **Rename**. The command opens the same rename dialog as **Book → Rename** and acts on the clicked book. Keep **Rename** in the top **Book** menu.

## Global settings

- Use `/data/settings.json` for the last open book or the closed-library state, the Pomodoro focus and break durations, and the editor font family and size. Keep each book's open page and cursor position in its own book file.
- On first use, WriterOS carries over the last-open book or closed-library state from the previous `.active-book` marker. Missing preferences use the current defaults. Settings use the same atomic file-write procedure as book data.

## Pomodoro bell

- Play a short bell through the built-in audio output when the focus timer expires and when the break timer expires. Play it once per expiry. Pausing or stopping the timer leaves it silent.
- Preserve the configured duration of each phase across restarts. Keep the current timer controls and countdown display.

## Editor font

- Add font family and size controls to **View**. Apply both changes immediately in the editable page, keeping the current text and cursor. Remember the choices across books and restarts.
- Choose **View → Editor font and size**. DejaVu Sans, Literata, and Source Serif 4 are available offline from 12 to 36 pixels. The default is DejaVu Sans at 18 pixels. [Literata](https://github.com/googlefonts/literata), [Source Serif 4](https://github.com/adobe-fonts/source-serif)

## Acceptance checks

- Reorder items across sections and chapters, then rename and reopen the book. Verify the prefixes, page heading, editable names, and numbering.
- Move and copy batches of all three item types. Check source order, nested content, identities, autosave, and rejection of invalid destinations. Check that the same shortcuts and menu commands still cut, copy, and paste text in the page editor.
- Select one book, then right-click a different book and choose **Rename**. Verify that the dialog shows the clicked book's name and that saving updates that row. Verify that **Book → Rename** still works.
- Change both timer durations and the font family and size. Restart WriterOS and verify the settings and last-open book. Close the book, restart, and verify that the library stays open. Check upgrades from the existing active-book marker.
- Let a short focus period and break expire. Verify the bell on each transition in QEMU with audio enabled, then verify audible playback through the ThinkPad 11e speakers.

## Verification · 15 December 2026

- The 10.0.0 USB image is 739,266,560 bytes. SHA-256 is `ee8b8a4d28805c59a9a4a43166dac63da598ca800a5ec1470a67089a85daf703`. Both GPT tables passed CRC checks. The Ubuntu WSL2 build reused the pinned Buildroot 2025.02.20 toolchain and built Linux 6.12.120, LVGL 9.6.0, and WriterOS 10.0.0. The build and production desktop/network audit exited successfully. [Image](../out/release/WriterOS-M10-x86_64-UEFI.img) · [Build record](../out/release/WriterOS-M10-x86_64-UEFI.build.txt)
- The Ubuntu host tests passed 20,384 core assertions under ASan and UBSan. The sample schema and BigTestBook checks passed. Windows CTest passed 20,363 core assertions. Framebuffer checks passed at 1024×600, 1280×720, 1366×768, and 1920×1080 on both hosts. [Ubuntu log](../out/m10-host.log) · [Windows log](../out/m10-host-windows.log)
- QEMU 11.1.0 used OVMF and `-nic none`. The five-second default entry booted from USB and reached input 11.67 seconds after GRUB launched it. Installer cancellation preserved both disposable images. An installation onto a virtual SATA disk booted without the USB and reached input after 8.47 seconds. [USB boot menu](../out/test-evidence/m10-installer-199af449/usb-default/boot-menu.png) · [Installed shell](../out/test-evidence/m10-installer-199af449/installed-boot/installed-shell.png)
- QEMU verified that Edit menu text cut and paste preserved the text, Ctrl+click copied multiple pages with independent files, Shift+Down selected chapters for a cross-section move, and section copies received new IDs in book order. It also verified that right-click Rename targeted the clicked book, and that font and timer choices survived reboot. [Multi-selection](../out/test-evidence/m10-editor-38f6d6e4/edit/multi-selection.png) · [Renamed book](../out/test-evidence/m10-editor-38f6d6e4/edit/library-renamed.png) · [Font after reboot](../out/test-evidence/m10-editor-38f6d6e4/reboot/font-after-reboot.png)
- The QEMU audio capture contains a bell at each transition during a one-minute focus period and a one-minute break. Hardware checks, including playback through the ThinkPad 11e speakers, are pending. [Audio recording](../out/test-evidence/m10-audio-185f0295/bell/bells.wav)
