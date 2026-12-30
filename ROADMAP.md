# WriterOS roadmap

## After 11.0.0

1. **Release and hardware verification.** Complete the ThinkPad 11e checklist for each release. Record results for other UEFI laptops by model and firmware.
2. **Storage and recovery.** Exercise read-only recovery, accidental power loss, full storage, and manuscript backups on real media. Revisit offline A/B system updates when a migration and rollback design is ready.
3. **Writing workflow polish.** Prioritise keyboard navigation, low-resolution display behaviour, and reproducible editor or large-book performance issues from writers.

The milestone sections below preserve development history. Current user-facing behaviour is documented in the [user guide](docs/user-guide.md).

The roadmap protects the small appliance architecture. A later milestone may add capability, but it must not turn the production image into a general-purpose desktop or silently add networking.

## Milestone 0 — specification and decisions

Status: this handover package.

- Product requirements, architecture, UI contract, JSON schema, sample data, test plan.
- Pinned baseline and explicit unknowns.
- No claim of implementation.

## Milestone 1 — bootable graphical shell and Organizer

Status: implemented, with QEMU verification documented and ThinkPad 11e validation pending.

- Buildroot x86_64 UEFI image with BusyBox.
- Direct LVGL DRM/KMS output.
- libinput pointer/keyboard, visible cursor, keyboard focus.
- Top menu, Organizer, placeholder detail pane.
- Book JSON load/validation.
- Add, rename, same-parent reorder, confirmed delete.
- Safe explicit save/reload and backup recovery.
- QEMU/OVMF acceptance and ThinkPad 11e validation.

Exit: the user can boot, see and modify a persistent book structure without a desktop.

## Milestone 2 — distraction-free page editor

Status: implemented. See [Milestone 2 controls and verification](docs/MILESTONE_02.md).

- Plain-text/Markdown-oriented page content stored in `contentFile` paths.
- Unicode text input, cursor, selection, clipboard limited to the local session, scrolling.
- Autosave with debounce and crash recovery journal.
- Word/character count and simple preview.
- Undo/redo for content and structure commands.
- Cross-parent move and optional keyboard-first reparenting; evaluate drag-and-drop only after accessibility tests.
- Project-level consistency checks for orphan/missing content files.

Exit: the appliance supports reliable daily drafting, while export and project management remain limited.

## Milestone 3 — project workflow

Status: implemented, with QEMU verification documented and physical laptop validation pending. See [Milestone 3 controls and verification](docs/MILESTONE_03.md).

- Provide a Windows-readable project partition on the WriterOS USB image.
- Enforce the Organizer hierarchy `Book → Section → Chapter → Page`.
- Manage multiple named books through a project dialog.
- Export a complete book as one HTML file or one Markdown file.
- New project from template, rename, archive, and explicit local backup/export to a mounted user-selected medium.
- Search, snapshots/version history, import/export to documented open formats.
- Validate the new project format on open and import.
- Power/battery status, brightness, clean shutdown, lid/suspend evaluation.

### Windows access to project files

Give the project partition a Windows-recognised GPT data type and a clear volume label. With WriterOS shut down, Windows File Explorer should expose the project files through a drive letter. All books and Markdown pages belong on that volume. Keep the EFI and Linux system partitions separate.

Evaluate NTFS with Linux's NTFS3 driver. Verify Windows recognition and a complete save, shutdown, Windows access and WriterOS reboot cycle before accepting the filesystem. Confirm that atomic replacement, directory sync and draft recovery still work, including when a write fails. WriterOS must never auto-format or overwrite an existing drive.

### Book project dialog

- Create a book and enter its project name. Save the current book as a project and open a previously saved project from the dialog.
- Show the active project's saved name at the top right of the WriterOS window, beside the save status. Update it when a project opens or its name changes.
- Before switching projects, let the writer save or discard pending changes, or cancel the switch. A failed save or open keeps the current project available.

### Single-file book export

- Offer HTML and Markdown as export formats. Each export produces one self-contained UTF-8 file containing the book title and every page in Organizer order. The project remains available for editing after export.
- Use headings such as **Section 1** and **Chapter 1**, with their titles. Number sections and chapters consecutively across the whole book.
- Put **Page 1**, **Page 2**, and so on at the end of each Organizer page's content, with numbering continuous across chapters and sections.
- Verify both formats with a book that has multiple sections, chapters and pages. Check that the export order matches the Organizer and each page appears once.

### Organizer hierarchy

- The book contains only sections. Every **Add Section** action creates a top-level section. Remove **Add top-level section** as a separate command.
- Sections contain only chapters. Add Chapter requires a destination section.
- Chapters contain only pages. Add Page requires a destination chapter. Pages cannot contain children.
- Apply the same rules to file validation, imports, moves and reloads. Keep ordering within each parent.
- Start a fresh project library for Milestone 3. Existing development images and their data remain separate.

## Milestone 4 — production hardening

The requested writing workflows and read-only recovery boot entry are implemented. Hardware acceptance and release verification are tracked in the [Milestone 4 notes](docs/MILESTONE_04.md).

- Name the left book outline **Organizer** throughout the interface and source.
- Supply **BigTestBook** as a native test project with 200,000 random words, 800 pages and 10 chapters.
- Let writers use Move Up or Move Down across Organizer boundaries. A page at either end of its chapter moves into the adjacent chapter in book order. A chapter at either end of its section moves into the adjacent section. Preserve the Section → Chapter → Page hierarchy and keep the moved item selected.
- Add a right-click menu on section and chapter rows with an action to edit their précis. Save the précis with the book and display it below the item count in the detail pane.
- On exit, save the open page ID and cursor position in the book JSON. Restore both when the project reopens, with a safe fallback if the page is gone or the text has changed.
- Add a **Project** menu. While a book is open, its only project-management action is **Close Book**. Closing returns to a modal project list on the left, with actions to open, create, or rename a project.
- Read-only root filesystem, separate durable data, recovery image.
- A/B system image/update design if offline updates are required.
- Verified/reproducible build metadata, licence/SBOM output, vulnerability review.
- Secure Boot signing strategy only if the owner chooses to manage keys.
- Broader ThinkPad 11e generation matrix, soak tests, power/performance tuning.
- Accessibility and long-session usability testing.

## Milestone 5 — project library and menus

The project library and menu changes are implemented. See [Milestone 5 controls and verification](docs/MILESTONE_05.md).

- Whenever no book is open, show the project list in the left pane in place of the Organizer. Use this in-window list as the project picker. Put **Project** in the menu-bar slot normally occupied by **Structure**.
- Put **Create**, **Open**, and **Rename** in the **Project** menu while the library is visible. **Open** and **Rename** act on the selected project. Opening a book restores the Organizer and **Structure** menu. While a book is open, **Close Book** is the sole command in **Project**.
- Use **Ctrl+Down** and **Ctrl+Up** to move through the project list when the library is visible, and scroll the selected row into view.
- Fix the missing-glyph rectangles in the menu labels for **Delete**, **Import Markdown page**, **Export as Markdown**, **Export as HTML**, and the existing **Back up project** command. Verify supported glyphs for all remaining menu labels.
- Keep **Save snapshot** as the single action for saving a separate version of a book. Remove **Back up project** from **File**.

## Milestone 6 — Organizer, import, and search

- Require a selected section to add a chapter and a selected chapter to add a page. Add sections at the book root.
- Add **Move to Top** and **Move to Bottom** within the selected item's current sibling list.
- Let both import commands browse folders and choose files, with support for entering a folder or file path directly.
- Move **Find in book** to **Search** and add reviewed or all-at-once replacement for literal text and Perl-compatible regular expressions.
- Fit all three save-changes buttons at the minimum supported resolution.

## Milestone 7 — book library, snapshots, and editing

- Use the **Book** menu and title-based folders in **WriterOS Data → Books**. Include BigTestBook in the book list and remove Import project.
- Store snapshots under the book folder and confirm before restoring into the open book.
- Add proportional mouse-draggable scrollbars to the editor, Organizer, and book list.
- Make **Scroll to Top** and **Scroll to Bottom** jump the Organizer highlight. Insert a new top-level section above a selected chapter's section.
- Support chapter summaries through the context menu, remove the chapter `C` marker, and support key repeat and line and page navigation in the editor.
- Default **Ctrl+F** to a page search when editing and offer a whole-book search in the same dialog.

## Milestone 8 — startup and writing tools

- Show a short WriterOS startup splash, with USB boot as the default and whole-drive installation available on this and future release images.
- Put scoped find and replace in the Organizer and page editor context menus. Use the same search form in each context.
- Let section and chapter context menus rename their selections. Number pages automatically within their chapter, section, and book, and show the chapter in the editor heading.
- Provide a focus and break timer with adjustable durations and a countdown in the status bar.

## Milestone 9 — Organizer autosave and USB synchronisation

The 9.0.0 image has passed the Milestone 9 QEMU checks. See the [controls and verification](docs/MILESTONE_09.md).

- Autosave Organizer changes independently of page edits.
- Rename sections, chapters, and pages using editable names with automatic type prefixes. Number pages consecutively across the book.
- Edit page summaries from **Structure** and the page's Organizer context menu. Show the section, chapter, page, and summary above the page text.
- Synchronise a book with a folder on attached USB storage in both directions. Preview the file changes and ask for confirmation before applying them.

## Milestone 10 — Organizer editing and writing preferences

The 10.0.0 image passed the Milestone 10 QEMU checks. See the [controls and verification](docs/MILESTONE_10.md).

- Number sections and chapters automatically, with editable names after the numbered prefixes.
- Add multi-selection and cut, copy, and paste to the Organizer, using the same **Edit** menu and shortcuts as the page editor.
- Offer **Rename** in the right-click menu for each book in the library and in the top **Book** menu.
- Store the last-open book, Pomodoro durations, and editor font preferences in a global settings file.
- Ring a bell at the end of a focus period and a break. Offer editor font family and size controls in **View**.

The [10.0.1 release](docs/RELEASE_10_0_1.md) fixes the Pomodoro and menu bar, adds numbered ZIP exports to USB, and adds the offline command shell.

## Milestone 11

The open book's File menu offers Markdown, HTML, Word, and ZIP exports. Each format supports external USB and internal storage, with a confirmation before replacing an existing file. The offline shell adds GNU utilities, Vim, Info-ZIP, and procps-ng. [Release and test checklist](docs/MILESTONE_11.md)

## Milestone 12 — Organizer navigation and editing

- Move **Close Book** to **File** while a book is open. Arrange the menus as **File**, **Edit**, **Structure**, **Search**, **View**, **Pomodoro**, **Tools**, **Help**. Keep the book library actions available while no book is open.
- Add **Cut**, **Copy**, and **Paste** to the Organizer context menu using the existing structure clipboard rules.
- Add **Prev**, **Next**, and **Curr** immediately to the right of **Help**. A left click on an Organizer item records that item in the open book's navigation history. **Prev** and **Next** move backward and forward in that history. **Curr** goes to the most recent item recorded. Using the history controls adds no entries. Restore each book's history when it reopens in the same session.
- Show the names of pages whose text has been edited this session in green, along with the names of their chapters and sections.
- Double-click a word or word-like token in the page editor to select it for cut or copy.
- Add multi-level text **Undo** and **Redo** to **Edit**. Keep one text-edit timeline per book and jump to the affected page when undoing or redoing an edit. Use **Ctrl+Z** and **Ctrl+Y**, matching the structure shortcuts and preserving their Organizer behavior.
- A session lasts until Linux reboots. Keep each book's navigation history, text edit highlights, and text undo and redo history when switching books or restarting WriterOS within the same Linux boot.

## Milestone 13 — toolbar and Organizer controls

See the [Milestone 13 requirements and verification](docs/MILESTONE_13.md) for the toolbar groups, Organizer moves through Cut and Paste, aligned menu shortcuts, and the Windows QEMU display mode.

## Milestone 14 — Wi-Fi hotspot and book transfers

- **M14-01** Add a password-protected local Wi-Fi hotspot that the writer can start and stop. Keep ordinary startup offline and keep internet forwarding disabled. Verify hotspot operation on the ThinkPad 11e.
- **M14-02** Serve a simple book transfer page on the hotspot. Offer Word (`.docx`), Markdown, HTML, and ZIP downloads from the same export code used by the WriterOS File menu. Test the transfers in QEMU and from a second device connected to the hotspot.
- **M14-03** Accept WriterOS ZIP uploads through the same page and import each validated bundle as a separate book. [Milestone 14 requirements and verification](docs/MILESTONE_14.md)

## Milestone 15 — preliminary requirements

- **M15-01** Replace the Wi-Fi hotspot and Book Sharing website with wired file sharing on an internal installation. Obtain an IPv4 address from the local network's DHCP server. Offer authenticated SMB with read-only Books and Exports and writable Incoming.
- **M15-02** Add a system-wide login for WriterOS.
- **M15-03** Store each complete active book in one `book.json`, including every page's text. Keep the Organizer hierarchy, stable item IDs, and existing editing features. Convert existing books with a recoverable copy. Store each snapshot as a self-contained JSON revision. Load the active book once and keep lookups and saves responsive on large manuscripts. Preserve atomic saves and external change detection.
- **M15-04** Make whole-book Markdown round-trip. Put JSON metadata at the top with the book and Organizer structure, item IDs, names, and summaries. Use page IDs in the Markdown body so edited text can be matched back to its pages and imported into a complete book JSON. Test that export and re-import preserve structure, metadata, and text.
- **M15-05** Keep Word and HTML as reading exports without the JSON header. Export the complete current `book.json` as the single file in a ZIP archive.
- **M15-06** Share over Ethernet or a saved Wi-Fi connection to an existing LAN. Show both connection states in the menu bar. Reuse the internal WriterOS UEFI boot entry on reinstall.
- **M15-07** Place page JSON above its manuscript text and book JSON at the end of whole-book Markdown. Wrap prose for editing in an external text editor and import the edited result as a separate book.
- **M15-08** Edit menu, Organizer, and page editor colours in Tools and persist them in global settings.
- **M15-09** Apply common Markdown tags from the page heading and editor context menu with ordinary text undo and redo.
- **M15-10** Fix UEFI registration on reinstall and repair the boot entry of an existing WriterOS drive without reinstalling. Verify creation, repair, and repeated installation on virtual NVMe.
- **M15-11** Grow a different vine from a random screen edge at startup. Let branches, leaves, and red and white flowers develop over about 15 seconds before the writing interface appears.
- **M15-12** Enlarge the title and splash panel, contain the vine within the panel, and scale the full growth sequence to a configurable duration of 10 seconds by default.
- **M15-13** Manage interface colours through View, with a lighter green accent, RGB sliders, named setups, and restoration of built-in setups.
- **M15-14** Explain sign-in and file-sharing credentials in a centred first-run password setup dialog.

## Deferred unless explicitly authorised

- General-purpose networking, Bluetooth, an on-device browser, email, cloud sync, remote login, telemetry, analytics, or an app store.
- Document comparison, a graphical review screen, session change review, and merging edited Word or Markdown exports back into a book.
- General desktop applications or arbitrary package installation.
- Proprietary document formats as the canonical storage format.
- Automatic updates over a network.
- Destructive USB imaging from within WriterOS.

Review the exposure and product scope of any future networking beyond local book transfers.
