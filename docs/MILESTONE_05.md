# WriterOS Milestone 5

**Project → Close Book** returns to the project list in the left pane. Select a project with the pointer or use **Ctrl+Up** and **Ctrl+Down** to move through the list. The selected row scrolls into view. The **Project** menu offers **Create**, **Open**, and **Rename**. Press **Enter** or double-click a project row to open it. **F2** renames the focused row.

Opening a book restores the **Organizer** and **Structure** menu. The **Project** menu offers **Close Book**. Shutting down from the project list returns to it on the next boot. Shutting down from a book restores its saved page and cursor.

While the list is visible, **File** offers **Import project**, **Create from template**, and **Archive project**. Opening an archived book restores it to active projects. To use the bundled 200,000-word test book, select **File → Import project** and enter `/usr/share/writeros/BigTestBook/book.json`. The editable copy is stored on the data partition.

With a book open, **File → Save snapshot** saves a separate version. Use **File → Version history** to restore a snapshot as a separate project. Backups from earlier releases can be opened through **File → Import project** by selecting their `book.json`. [Milestone 4 book-editing controls](MILESTONE_04.md)

## Run in QEMU on Windows

From the WriterOS repository in Windows PowerShell 5.1 or PowerShell 7, make a test copy once and boot it.

```powershell
Copy-Item .\out\release\WriterOS-M5-x86_64-UEFI.img .\out\writeros-m5-qemu.img
.\scripts\run-qemu.ps1 .\out\writeros-m5-qemu.img -UsbBoot
```

Use the second command on later runs to reopen projects on the same test copy. **Ctrl+Q** shuts down the guest. The release image is a whole-disk USB image. Writing it replaces the target drive's project data.

## Release verification

`out/release/WriterOS-M5-x86_64-UEFI.img` is 739,266,560 bytes (705 MiB). Its SHA-256 is `03a33d4656cd4e20629584f3fb3cd240e5d70963fde9e349122c41802829d13f`. The release directory contains the checksum, component hashes, CycloneDX SBOM, and licence notices. The image was rebuilt with WriterOS 5.0.0 in Ubuntu WSL2 using Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, and cJSON 1.7.19. [Source pins and archive hashes](../versions.lock)

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. ASan and UBSan core tests, schema checks, and BigTestBook counts passed. |
| Windows MSVC build and `ctest --test-dir out/host-build -C Debug --output-on-failure` | Exit 0. Core tests and UI smoke tests passed, including a scrollable project list, rename and open, and menu glyph coverage. |
| `sh scripts/build.sh` and `sh scripts/audit-image.sh` | Exit 0. The build reused the pinned WSL Buildroot output. The offline production audit and primary and backup GPT checksum checks passed. |
| QEMU 11.1.0, OVMF USB boot, `-nic none` | Verified the library with 21 projects, keyboard selection and scrolling, project creation and rename, the menu changes, and the closed-library and open-book states after reboot. Initial boots reached initialized input 9.4 to 9.7 seconds after GRUB. |
| Milestone 4 revision 2 regression | QEMU verified cross-parent moves, section and chapter summaries, cursor persistence, and read-only recovery. The final image imported BigTestBook, restored Page 800 on reboot, and restored a snapshot as a separate project. The Markdown export matched all 800 pages and 200,000 words in order. |
| ThinkPad 11e | Physical hardware testing was skipped. |
