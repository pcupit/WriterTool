# WriterOS Milestone 11

## Export the open book

Open a book and use **File → Export as Markdown**, **Export as HTML**, **Export as Word**, or **Export as ZIP**. Word exports use `.docx` with heading styles for sections, chapters, and pages. ZIP contains the complete book folder, including its JSON, page files, and snapshots.

WriterOS lists attached USB drives first and also offers **Internal storage**. USB exports go to the root of the chosen drive. Internal files go to `exports` on **WriterOS Data**. If you just connected a USB drive, choose **Refresh**.

The default action creates a file such as `My Book-2026-12-16-001.docx`. The suffix advances for each export of that format, book name, date, and destination. Choose **Replace an existing file**, select the file, then choose **Replace file** to keep its existing name. **Cancel** at the confirmation keeps that file as it was. Choose **Eject USB** after exporting when you're ready to unplug the drive.

## Offline command shell

Open **Tools → Command shell** or press **Ctrl+F12**. Use `exit` or **Alt+F1** to return to the book. The shell runs as an unprivileged user and includes Bash, Python 3, GNU Coreutils, Diffutils, Findutils, Gawk, Grep, Gzip, Sed, and Tar, plus `file`, `less`, Vim, Zip, UnZip, procps-ng, and PSmisc. BusyBox handles system startup.

## Release verification

- `WriterOS-M11-x86_64-UEFI.img` is 739,266,560 bytes. Its verified SHA-256 is `d0ac3102cbed6e263b22e66f486be38e86c9f6ad10cbdd3b5d50b6a8cdd8cde1`. The GPT headers and partition tables passed verification. The build record in `out/release/` lists the source and configuration hashes. The release uses Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, Bash 5.2.37, and Python 3.12.16.
- The release reused the pinned Buildroot toolchain in Ubuntu WSL2. `sh scripts/test-host.sh` and Windows `ctest --test-dir out/host-build -C Debug` both exited successfully, including the core and four-size framebuffer tests. Ubuntu also passed the schema checks and ran the host tests with sanitizers.
- QEMU 11.1.0 with OVMF booted the USB image and installed to a disposable internal SATA image. GRUB to initialized input took 11.5–12.9 seconds from USB and 10.1 seconds from the installed image.
- All four formats exported to emulated FAT32 USB and internal NTFS storage, and internal export worked with no external drive present. The tests inspected the resulting manuscript files and verified numbered filenames, explicit replacement, and USB eject. The Word package was checked by parsing its XML parts.
- The BigTestBook ZIP contained 800 pages and 200,000 words. QEMU took 3.8 seconds to write the ZIP and 4.7 seconds to write the Word export. Replacing that Word file kept its name and the document contained all 10 chapter and 800 page headings.
- The QEMU shell ran as the `writeros` user and resolved 19 common commands to GNU or upstream binaries. `sh scripts/audit-image.sh` passed the production desktop and network audit.
- This release still needs ThinkPad 11e and Microsoft Word checks. QEMU logs and screenshots are in `out/test-evidence/`.

## ThinkPad 11e checklist

**Test date** ____________________  
**WriterOS version** ____________________  
**ThinkPad model or generation** ____________________

Mark each check **Pass**, **Fail**, or **Not tested**. Record any error message or unexpected result in the last column.

| Check | Steps and expected result | Result | Issues or notes |
| --- | --- | --- | --- |
| USB boot | Boot from USB using the default menu item. Verify the internal-drive installer appears in the boot menu. | | |
| Export to USB | Open a test book and type `Milestone 11 export test` on a page. Connect a separate USB drive. From **File**, export Markdown, HTML, Word, and ZIP. The USB drive should appear first, and all four files should contain the latest edit. | | |
| Numbered filenames | Export Word to the same USB drive again. A second numbered `.docx` should appear and the first should remain available. | | |
| Cancel overwrite | Add `Updated export` to the page. Choose **File → Export as Word → USB drive → Replace an existing file** and select the first `.docx`. Choose **Cancel**. Check that the first file still contains the original text. Eject the drive before moving it to Windows to check, then reconnect it to continue. | | |
| Confirm overwrite | Repeat the selection and choose **Replace file**. The first file should keep its original name and now contain `Updated export`. | | |
| Open in Microsoft Word | Use **Eject USB** and open the replaced `.docx` in Word on Windows. It should open without a repair prompt. Check the book title, section and chapter headings, page headings, and updated text. | | |
| Export to internal storage | Boot the installed WriterOS and choose **Internal storage** while the export USB drive is attached. Disconnect the export USB and repeat. The success dialog should show **WriterOS Data / exports**. Press **Ctrl+F12**, run `ls -l /data/exports` to check for the files, then type `exit` to return to the book. | | |
| BigTestBook ZIP | Open **BigTestBook**, export a ZIP to USB, and eject the drive. Open the ZIP on Windows and check for the complete book, including its 800 page files. | | |
| Command shell | Press **Ctrl+F12**. Run `ls --version`, `vi --version`, `zip -v`, `unzip -v`, and `top -b -n 1`. Type `exit` and verify the open page is still selected. | | |

### Additional issue details

- **Check and steps to reproduce** ____________________________________________
- **Expected and actual result** _____________________________________________
- **Screenshot, error message, or filename** __________________________________
