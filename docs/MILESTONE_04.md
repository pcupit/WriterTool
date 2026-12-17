# WriterOS Milestone 4

## Revision 2

The left book outline is named **Organizer** in the app and source. The Organizer shows chapters and pages for the active book, whose name appears at the upper right.

**BigTestBook** contains 200,000 seeded random words across 800 pages and 10 chapters. It has one section, 80 pages per chapter, and 250 words per page. To open it from the USB image, choose **Project → Close Book**, then **Import** in the project library. Enter `/usr/share/writeros/BigTestBook/book.json`. WriterOS creates an editable project on the data partition. The standalone `BigTestBook.zip` contains the same project as `book.json` and 800 Markdown files.

To generate the portable project and ZIP again, run this command in a fresh output directory.

```powershell
python scripts/generate-bigtestbook.py out/fixtures/BigTestBook --archive out/fixtures/BigTestBook.zip
```

On Linux, project copies flush their staged pages together before publishing the project. A failed copy leaves the published project list intact.

## Book editing

**Structure → Move Up** and **Move Down** reorder an item among its siblings first. At a chapter boundary they put the page at the end of the preceding chapter or the start of the next chapter. They follow book order across section boundaries. A chapter likewise crosses into the preceding or next section. The Organizer opens the destination and keeps the item selected. **Ctrl+Up** and **Ctrl+Down** run the same commands. **Ctrl+M** still supports a move to any eligible parent.

Right-click a section or chapter in the Organizer, or use **Shift+F10** on the selected row, and choose **Edit summary**. Type a précis of up to 1,024 characters and choose **Apply**. Leave the box empty to clear it. The summary appears below the item count. Save the book to keep the change.

Saving, closing, or shutting down with a page open records its UUID and character position in `book.json`. Reopening restores the page, expands its parents, and puts keyboard focus at the saved caret. If the text is shorter, the caret goes to its end. If the page is missing, the Organizer opens at its first section. The new JSON fields are optional, so Milestone 4 can open Milestone 3 books directly.

## Project library

While a book is open, **Project → Close Book** is the project management action. **Ctrl+W** also closes it. For pending changes, choose **Save and close**, **Discard changes**, or **Cancel**. The left-hand project library opens when the book closes. Select a book to open it, use **New book** or **From template** to create one, or use **Rename** beside a closed book. Import and archive are also available in the library. **Ctrl+O** opens the Project menu when editing, or the library when no book is open.

Shutting down with an open book reopens it on the next boot. Shutting down from the library reopens the library. Restoring a snapshot adds a separate book to the library. Close the current book to open the restored one.

## USB image and recovery

The revision 2 x86_64 UEFI image is `out/release/WriterOS-M4-r2-x86_64-UEFI.img`. Writing the entire image creates a fresh data volume. Use a spare USB or copy existing project files off the target drive first.

Choose **WriterOS Recovery (read-only)** in the GRUB menu on the same USB to inspect saved books and recoverable drafts. This mode places the data partition in block-device read-only mode before mounting it, and WriterOS disables saves. Reboot into **WriterOS** for normal editing. The Linux root always mounts read-only. The project files remain on the separate NTFS **WriterOS Data** volume.

## Run in QEMU on Windows

Open Windows PowerShell 5.1 or PowerShell 7 in the WriterOS repository. Create the test copy once, then boot it with the Windows QEMU runner.

```powershell
Copy-Item .\out\release\WriterOS-M4-r2-x86_64-UEFI.img .\out\writeros-m4-r2-qemu.img
.\scripts\run-qemu.ps1 .\out\writeros-m4-r2-qemu.img -UsbBoot
```

Choose **WriterOS** at the boot menu or let the default entry start. **Ctrl+Q** shuts the guest down. Use the second command on later runs to reopen the same test copy and keep its books.

## Revision 2 verification

The x86_64 UEFI release image is 739,266,560 bytes and has SHA-256 `d92d1f55381ce3a10902c0960e0736a3003ddb1b85f518e33997e7853c3da6a6`. The 752,388-byte `BigTestBook.zip` has SHA-256 `bfe8f00e63a86a3b5b8d0a3487a1babf7945c0f1ab5062c2d23c465d3bcca1e0`. Build sources and hashes are pinned in [versions.lock](../versions.lock).

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. Linux ASan and UBSan tests, failed-copy handling, schema validation, and BigTestBook page and word counts passed. |
| Windows build and `ctest --test-dir out/host-build -C Debug --output-on-failure` | Exit 0. Core and UI smoke suites passed. |
| `sh scripts/build.sh` and `sh scripts/audit-image.sh` | Exit 0. The rebuilt WriterOS 4.0.1 package passed the production linkage and desktop/network audit. Both GPT tables passed checksum verification. |
| QEMU 11.1.0 USB and OVMF, no guest NIC | Booted from GRUB to initialized input in 7.55 to 10.56 seconds. Verified the Organizer heading, the 800-page import in about two seconds, Page 800 after reboot, adjacent page and chapter moves, both précis, and read-only recovery. The exported Markdown matched all 800 original page texts in order. Expanding all 811 Organizer rows at once caused a pause in QEMU. |
| ThinkPad 11e | Physical hardware testing was skipped. |

## Original release verification

The original raw image is `out/release/WriterOS-M4-x86_64-UEFI.img`, 739,266,560 bytes. Its SHA-256 is `2f2480747fe84427a32cbc7d5c1e0a275a828da0fbf7c81c19e5e078f09bce0f`.

The image was built with Buildroot 2025.02.20 and GCC 13.4.0 in Ubuntu WSL2. QEMU 11.1.0 ran from `C:\Program Files\qemu\qemu-system-x86_64.exe` with `share\edk2-x86_64-code.fd`, `share\edk2-i386-vars.fd`, and no guest NIC. `out/release/` contains the SHA-256, build metadata with image-component hashes, a CycloneDX SBOM, and Buildroot's target licence manifest and notices. Exact source archives and hashes are in [versions.lock](../versions.lock).

| Check | Result |
| --- | --- |
| `sh scripts/test-host.sh` | Exit 0. Linux ASan and UBSan model tests and JSON Schema checks passed. |
| Windows MSVC build and CTest | Exit 0. Core tests and framebuffer tests passed at four resolutions. The cursor-only save regression and delayed background checkpoint both passed. |
| Windows PowerShell 5.1 launcher | The published image booted from a disposable USB copy. GRUB to initialized input took 13.64 seconds, and shutdown unmounted data and returned exit 0. |
| `sh scripts/build.sh` and production audit | The release build exited 0 and produced the verified image and metadata. The image from a repeat assembly matched the release SHA-256. The exact release's production linkage, package list and offline configuration audit exited 0. |
| QEMU book editing | Both directions of cross-boundary movement were exercised. The saved JSON retained the same page UUID, the moved hierarchy, the section and chapter précis, and the cursor offset. The reopened editor inserted a character at the expected point. All 148 characters in the rapid typing regression saved verbatim. The keyboard context menu opened with Shift+F10. |
| QEMU projects | Closed-book library, cancellation, discard, save and close, rename, create, cold reboot to the library, and reopen were exercised. Direct read-back verified the moved page and all five page numbers in both exports. |
| QEMU recovery | After a forced stop, the durable checkpoint reopened and saved the original text verbatim. The GRUB recovery shell opened on the test book and reported that Save was disabled. The test image had the same SHA-256 before and after recovery boot and shutdown. |
| Cold-boot timing | GRUB to initialized input took 7.35 to 15.69 seconds over three release USB boots while other checks were running on the same host. |
| Image partitions | Both GPT tables and partition arrays passed checksum verification. The data partition has the Microsoft Basic Data type and an NTFS boot sector. |
| QEMU idle | A Milestone 4 candidate completed 30 minutes idle with matching before and after framebuffer screenshots, followed by working input and clean shutdown. The published image passed a separate one-minute idle and input check. |
| Independent clean build | Build and production audit exited 0 after the interrupted build resumed. The independent image cold-booted in QEMU from emulated USB, reached initialized input in 9.13 seconds, and shut down with data unmounted in 2.55 seconds. The WriterOS executable, Linux kernel, EFI partition and NTFS partition matched the release byte for byte. The Linux root filesystem differed in 20 udev and input-tool files, including the absolute build path embedded in the `libinput` diagnostic program. The independent image SHA-256 was `d01da36e9afe4b9ce31dafe523e8af3f8f170443476735a39f0ad605e626fb43`. |

The long idle run used image SHA-256 `332a82faf8ebd123ac9d6c7dc0a8f2e093021b09f2ee1b61b38e8a8b3ad87934`, before the cursor-only-save and menu wording changes. During the run, host QEMU process samples showed a resident working set of about 288–312 MiB and roughly 4% of one logical CPU over the measured interval. Guest app memory, physical idle power and thermals still need measurement.

Buildroot's scanner completed against NVD mirror commit `33ea194833e7f0fe82526dc7e5ffced184b1a27b`. The release's `.advisories.json` contains 450 entries matched by package and version, including host tools. Full configuration and backport triage remains open. [Buildroot LTS security tracking](https://buildroot.org/lts.html) · [NVD mirror](https://github.com/fkie-cad/nvd-json-data-feeds)

WriterOS uses the cJSON parser. The cJSON Utils library implicated in CVE-2026-67215 and CVE-2026-67217 is absent from the image. WriterOS has no calls to the comparison API implicated in CVE-2026-67216. CVE-2026-16554 concerns 32-bit printing, and the image is x86_64. [cJSON patch recursion advisory](https://github.com/advisories/GHSA-5q3m-r3x7-8phg) · [cJSON patch atomicity advisory](https://github.com/advisories/GHSA-pr46-97qf-f32c) · [cJSON comparison advisory](https://access.redhat.com/security/cve/cve-2026-67216) · [cJSON 32-bit advisory](https://access.redhat.com/security/cve/cve-2026-16554)

The pinned 6.12.120 kernel source includes the relevant NTFS changes for CVE-2025-71289, CVE-2026-43127, and CVE-2026-53027. Kernel.org lists 6.12.121 in the same maintained series. [Linux kernel archives](https://www.kernel.org/pub/linux/kernel/v6.x/) · [NTFS locking advisory](https://security-tracker.debian.org/tracker/CVE-2026-43127) · [NTFS run-loading advisory](https://security-tracker.debian.org/tracker/CVE-2026-53027)

The ThinkPad 11e, its touchpad, display hardware, and Windows File Explorer access still need physical validation. The image uses unsigned UEFI boot. Offline A/B updates and signing depend on the owner's update and key-management choices. The recovery entry is built into the USB image.
