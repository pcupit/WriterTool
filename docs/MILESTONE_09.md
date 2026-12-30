# WriterOS Milestone 9

## Boot or install

The release image is `out/release/WriterOS-M9-x86_64-UEFI.img`. **Try WriterOS from USB (9.0.0)** is the five-second default. **Install WriterOS on the internal drive (9.0.0)** and **WriterOS Recovery** remain available. [Installation steps](MILESTONE_08.md#startup-and-installation)

## Organizer autosave

In Milestone 8, editing page text triggers autosave. A structure-only change leaves the book marked **Unsaved** until a manual save or a page text edit. Schedule a durable autosave when the Organizer structure or metadata changes, including when adding, deleting, moving, renaming, or editing an item's summary. Show **Saved** once the current changes are on disk.

## Names, page numbers, and summaries

- Let writers name and rename sections, chapters, and pages. WriterOS supplies the fixed prefixes **Section**, **Chapter**, and **Page**. The rename dialog edits only the name after the prefix. For pages, the automatic part also contains the page number. For example, `Page 12 — First sight` has the editable name `First sight`. An unnamed page displays simply as `Page 12`.
- Number pages consecutively from 1 in Organizer order across the entire book. Recalculate the numbers after an insert, deletion, or move of a page or a containing chapter or section. Preserve the page's name, summary, ID, and text when its number changes.
- Offer **Edit summary** in the **Structure** menu for a selected page and in the page row's right-click menu in the Organizer. Reuse the section and chapter summary editor, including the ability to clear the summary. Save the summary with the page's metadata.
- At the top of the page editor, show the current **Section**, **Chapter**, and **Page** in that order, with their names and the page number. For example, `Section — Beginnings / Chapter — Arrival / Page 12 — First sight`. Show the page summary directly below the heading and the editable page text below the summary.

Version 3 book files store the editable name and derive page numbers at runtime. WriterOS 9 opens version 2 books and uses the new format on save. Existing page text, IDs, and snapshots stay associated with their book.

## Synchronise a book with USB storage

Add **Synchronise** to the **Book** menu in the book library. This provides a way to take a complete editable book off a laptop running an internal WriterOS installation and to bring changes back. Let the writer choose the book and the matching folder on an attached Windows-readable USB drive. Allow a first copy to an empty USB folder and a copy from USB into the local library when the book is absent there. If both locations already contain a book, verify that the two folders contain the same book by its stored ID, even if their folder names differ.

1. Close the book to return to the library, select it, and open **Book → Synchronise**.
2. Choose a USB drive. WriterOS accepts writable FAT32, exFAT, and NTFS volumes. Choose **Refresh** if you just connected the drive.
3. For the first copy, choose **Copy selected book here**. At the USB drive's root this creates `Books/<book folder>`. For later copies or to bring back a USB-only book, browse into its folder and choose **Use this folder**.
4. Review the changes and confirm. Choose **Eject USB** and wait for the unmount confirmation before unplugging.

Compare files by relative path within the book folder and show a preview before writing anything.

| File state | Proposed change |
| --- | --- |
| File exists only on the laptop | Copy it to the USB folder. |
| File exists only on the USB | Copy it to the laptop's book folder. |
| Both copies differ and one has a newer modification time | Replace the older copy with the newer one. |
| Both copies have the same content | Skip the file. |
| Both copies differ and have the same modification time | Flag a conflict and keep both copies. |

For each proposed copy or replacement, show the relative path, the direction, and whether the destination file will be replaced. Show conflicts in the preview. Offer **Synchronise** and **Cancel**. A cancelled preview makes no changes. Files present on one side are copied, so a deletion on one drive does not delete the other drive's copy.

Preserve source modification times when copying. Keep the book structure, referenced page files, and included book subfolders together so the resulting book can open. Recheck the preview if the selected storage or files change before copying. Report failed or incomplete copies so the writer can tell whether the book is ready to take away.

## Acceptance checks

- **Autosave.** Rename or move an Organizer item and edit a summary without editing page text or pressing **Save**. Wait for **Saved**, close the book, and reopen it to verify the changes. Repeat after a restart.
- **Names and numbering.** Name and rename one item of each type. Confirm that the automatic prefixes and page number cannot be edited. Move a named page across chapters and sections and verify that the book renumbers, with the page's name, summary, and text still attached to it.
- **Editor heading and summary.** Open **Edit summary** from **Structure**, then edit or clear the same summary from the page's right-click menu. Check the order of the section, chapter, and page heading, the summary, and the editor on the page. Reopen to verify persistence.
- **USB synchronisation.** Boot WriterOS from a disposable internal QEMU disk and attach a separate USB image. Copy a complete book to the USB. With a file unique to each location and a newer version of an existing file on each side, check both directions in the preview. Cancel and verify that neither folder changed. Confirm the next preview, then reopen the resulting copies. Check that a repeated sync proposes no copies for matching files, and that different content with equal timestamps is flagged without an overwrite. Copy a USB-only book into the local library and open it.

## Verification · 14 December 2026

- The release image is 739,266,560 bytes. Its SHA-256 is `9c91bfff89438d37b9caf7b1abea503bc909f7c3ca856a635c559f85a6b92216`. The build record contains the component and source hashes. [Build record](../out/release/WriterOS-M9-x86_64-UEFI.build.txt)
- The Ubuntu WSL2 build rebuilt Linux 6.12.120 and WriterOS against the existing pinned Buildroot 2025.02.20 toolchain and LVGL 9.6.0. `sh scripts/test-host.sh`, `sh scripts/build.sh`, and `sh scripts/audit-image.sh` exited successfully. Windows CTest passed the core and four-resolution framebuffer checks. [Source pins](../versions.lock)
- QEMU 11.1.0 with OVMF and networking disabled booted the final USB image by default in 11.19 seconds from GRUB's boot message to input initialization. Installer cancellation preserved both disposable images byte for byte. An installation onto a disposable internal disk reached input in 9.63 seconds without the boot USB. [Boot menu](../out/test-evidence/m9-final/usb-default/boot-menu.png)
- In QEMU a page renamed **Harbour** kept its summary after moving from page 1 to page 2. The updated manifest was verified on the installed disk after a restart, with no page-text edit or manual save in that scenario. [Autosaved page](../out/test-evidence/m9-verified/autosave/page-after-autosave.png)
- With an installed NTFS image and a separate FAT32 USB image, verified the first copy, Cancel, and four file operations in the confirmed preview. These were one new copy and one newer-file replacement in each direction. The two versions of a file with the same modification time were preserved. Repeating sync displayed the remaining conflict with no proposed copies. Safe eject passed. A USB-only book was copied into the library and opened from the internal drive after a restart. [Two-way preview](../out/test-evidence/m9-final/confirm-sync/preview.png) · [Imported book](../out/test-evidence/m9-final/reopen-import/imported-page-after-restart.png)
- ThinkPad 11e hardware and USB sync with an external exFAT or NTFS volume remain untested for 9.0.0. All emulator tests used regular image files.
