# Milestone 15

| Requirement | Implementation | Evidence |
| --- | --- | --- |
| M15-01 | [LAN controller](../app/scripts/network.py), [share permissions](../buildroot-external/board/writeros/x86_64/rootfs-overlay/etc/writeros-smb.conf) | Offline QEMU and physical LAN checks below |
| M15-02 | [Local sign-in](../app/scripts/login.py) | First boot and subsequent sign-in |
| M15-03 | [Complete book persistence](../app/src/persistence.c), [background writer](../app/src/page_writer.c) | Save/reopen, migration, snapshot, external-edit, and large-book checks |
| M15-04 | [Markdown writer and importer](../app/src/export.c) | Metadata and text round trip |
| M15-05 | [Word and ZIP writer](../app/scripts/export-book.py) | Word and HTML output and one-entry ZIP |
| M15-06 | [Dual-link LAN controller](../app/scripts/network.py), [connection controls and indicators](../app/src/ui_network.c), [UEFI entry reuse](../buildroot-external/board/writeros/x86_64/writeros-efi.sh) | [Network regression tests](../app/tests/test_network.py), [UEFI regression test](../app/tests/test_efi.sh), and ThinkPad checks below |
| M15-07 | [Round-trip Markdown](../app/src/export.c) | [External edit and re-import regression](../app/tests/test_persistence.c) |
| M15-08 | [Colour dialog](../app/src/ui_colours.c), [global preferences](../app/src/settings.c) | [Colour and persistence regression](../app/tests/test_ui_smoke.c) |
| M15-09 | [Markdown editor commands](../app/src/ui_detail.c), [format menus](../app/src/ui_menu.c) | [Selection and undo regression](../app/tests/test_ui_smoke.c) |
| M15-10 | [UEFI utility backport](../buildroot-external/hashes/efibootmgr/0001-get-entry-return-on-match.patch), [installer and repair](../buildroot-external/board/writeros/x86_64/writeros-install.sh) | [Boot entry tests](../app/tests/test_efi.sh), [ThinkPad checklist](../TEST_PLAN.md#writeros-v1511-startup-and-nvme-boot-entry-repair) |
| M15-11 | [Vine growth and rendering](../app/src/splash.c), [startup sequence](../app/src/main.c) | [Startup animation checklist](../TEST_PLAN.md#writeros-v1511-startup-and-nvme-boot-entry-repair) |
| M15-12 | [Splash panel, title, and growth timing](../app/src/splash.c), [global settings](../app/src/settings.c) | [v15.1.2 startup and colour checklist](../TEST_PLAN.md#writeros-v1512-startup-and-colour-setups) |
| M15-13 | [Colour dialog](../app/src/ui_colours.c), [preset persistence](../app/src/settings.c) | [LVGL colour dialog regression](../app/tests/test_ui_smoke.c) |
| M15-14 | [First-run password setup](../app/scripts/login.py) | [v15.1.2 startup and colour checklist](../TEST_PLAN.md#writeros-v1512-startup-and-colour-setups) |

## WriterOS 15.0.0 validation

The local WriterOS 15.0.0 production image is 739,266,560 bytes. Its SHA-256 is `d35798ea2b351de405cdd94fd1695166457cc7a9abb2c5ba652d33e847a3ab4b`. The image build record and source-input hashes accompany the image in `out/release/`.

- QEMU 11.1.0 verified USB as the default, installation to a virtual internal drive, password setup and rejection, saved page text and cursor after reboot, and orderly shutdown. The sign-in prompt appeared 6–9 seconds after the GRUB boot selection in these runs.
- A disposable installed QEMU disk verified SMB over guest loopback. Books and Exports allowed authenticated reads and rejected writes. Incoming accepted a book JSON upload. Guest access was denied and the listener stopped after the check.
- The host passed the core sanitizer and LVGL framebuffer suites, including the legacy conversion, snapshot restore, Markdown and ZIP round trips, Word XML generation, and the 200,000-word fixture checks. The production audits verified the raw image, empty data partition, filesystem contents, and locked system accounts.
- Physical Ethernet, router DHCP, and a connection from Windows Explorer remain on the ThinkPad checklist.

## WriterOS 15.0.1 validation

The local production image is `out/release/WriterOS-M15-15.0.1-x86_64-UEFI.img` (739,266,560 bytes). Its SHA-256 is `db9cf398d924d02cde575846aa862fabb889b2cb5a0eda3444de01c04338797f`. The build record and source-input hashes accompany the image.

- QEMU 11.1.0 booted from USB by default and showed the sign-in prompt 7.75 seconds after GRUB started the kernel. Two installs to the same virtual disk reused the original EFI partition identifier and UEFI entry. The installed copy booted and displayed the Wi-Fi settings and both connection indicators.
- The final image booted to sign-in in 6.84 seconds in QEMU. Entering credentials through the Wi-Fi dialog connected it to a simulated WPA2 access point inside the guest. QEMU verified the IPv4 lease, connected address, and active Wi-Fi icon. The guest installed no default IPv4 route. The settings could be disabled and re-enabled, and the saved profile survived reboot.
- An installed QEMU guest verified authenticated SMB downloads, writes to Incoming, rejection of writes to Books and Exports, and rejection of guest access. The listener stopped when sharing was disabled.
- The host core, persistence, schema, framebuffer, and network tests passed. The UEFI tests cover both device path formats and preserve entries belonging to a different partition. The raw production image audit verified the empty data partition, shipped fixtures, and locked system accounts.
- Real Wi-Fi and Ethernet adapters, router DHCP, and Windows Explorer remain on the ThinkPad checklist.

## WriterOS 15.1.0 validation

The local image is `out/release/WriterOS-M15-15.1.0-x86_64-UEFI.img` (739,266,560 bytes). Its SHA-256 is `48547cfae7c77da47468dac46131851457620d71d77710bbdeb7406c1a1a7391`. The build record and source-input hashes accompany it.

- Host tests verified CRLF Markdown export, external edits and re-import, preservation of page names and summaries, and the existing HTML and ZIP exports. LVGL tests covered the colour dialog and Markdown formatting, including the context menu, link editing, and undo, at four resolutions.
- QEMU 11.1.0 booted from USB by default, listed the internal installer, and reached sign-in 8.28 seconds after GRUB started the kernel. The test selected text, added bold from the Markdown menu, saved the Night preset, and rebooted the same USB image to verify the saved text and colours.
- Follow the [15.1 test plan](../TEST_PLAN.md#milestone-151) for a physical check on the ThinkPad.

## WriterOS 15.1.1 validation

The clean local USB image is `out/release/v15.1.1/WriterOS-M15-15.1.1-x86_64-UEFI.img` (739,266,560 bytes). Its SHA-256 is `9f5dc123392b556f094a2375c07eaadbab908437088f03267b7b2e8bef21ad0e`. The build record and source-input hashes accompany it.

- QEMU 11.1.0 installed WriterOS on a virtual NVMe disk and created `Boot0004`. Repair reactivated it, removed the duplicate for that EFI partition, preserved the unrelated entry, and left the disk byte-for-byte unchanged. Reinstall reused the EFI partition identifier and `Boot0004`. The reinstalled system booted and accepted input 15.35 seconds after the display became ready.
- A disposable copy of the clean image booted from USB by default. Captures at 2.7, 7.4, and 13.8 seconds showed the vine growing from the edge, leafing out, and flowering. A second boot produced a different vine. The writing interface accepted input after 15.24 and 15.34 seconds respectively.
- The host core, LVGL framebuffer, schema, and UEFI regression checks passed. The production image audit and the separate clean image checksum passed.
- Confirm the splash and boot repair on the physical ThinkPad using the [v15.1.1 checklist](../TEST_PLAN.md#writeros-v1511-startup-and-nvme-boot-entry-repair).

## WriterOS 15.1.2 validation

The local USB image is `out/release/WriterOS-M15-15.1.2-x86_64-UEFI.img` (739,266,560 bytes). Its SHA-256 is `2675295e3118578fb4abe1c2def43d2c1da881d016c8d85c1a9d4a9653a85062`. This build uses Buildroot 2025.02.20, Linux 6.12.120, and LVGL 9.6.0. The build record and source-input manifest accompany the image.

- The core sanitizer, LVGL framebuffer, schema, and UEFI suites passed. Tests covered the splash-duration setting, RGB sliders, named setup persistence, and the restoration of a modified built-in setup. The raw-image audit and image checksum passed.
- At 1280×720, the centred splash panel measured 972×532, up from 640×360. Two rendered vines with different seeds changed only pixels inside the panel. Comparing one vine with and without the wordmark verified that 216 opaque stem and leaf pixels crossing the letters retained their original colours.
- QEMU 11.1.0 verified the default USB boot and the installer menu entry. The first-run dialog rejected mismatched passwords, and the saved password worked after reboot. The vine flowered at both durations, and the application accepted input after 10.43 seconds with the default and 4.45 seconds with the 4-second setting. The View menu opened the colour editor in the running image.
- Physical hardware checks are listed in the [v15.1.2 test plan](../TEST_PLAN.md#writeros-v1512-startup-and-colour-setups).

## ThinkPad 11e checklist

| Check | Pass / fail | Notes |
| --- | --- | --- |
| USB boots by default. Create a password, edit and save a page, shut down, then boot again. Sign in and verify the text and caret. | | |
| Boot and install on the intended internal test drive using the explicit installer menu. Boot the installation with the USB removed and set its own password. | | |
| Connect Ethernet to the router. Check that its icon turns green, then use **Tools → Network sharing**. Confirm that Windows can open the displayed address using the WriterOS credentials. | | |
| Unplug Ethernet. Join Wi-Fi through **Tools → Wi-Fi settings**. Verify the Wi-Fi icon, access from Windows, reconnection after reboot, and the effect of changing or disabling Wi-Fi. | | |
| Copy a file out of **Books** and **Exports** in Explorer. Try creating a file in each share and confirm that Windows rejects both writes. | | |
| Export Markdown or ZIP to internal storage, copy it through **Incoming**, then import it as a separate book. Verify the Organizer and a page edit. | | |
| Disconnect the last active LAN connection, or choose **Stop sharing**. Verify Windows loses access and sharing stays off after reboot until explicitly started again. | | |
| Reinstall onto the same disposable test drive. Verify the installer reuses its WriterOS UEFI entry. | | |
| Edit and save BigTestBook. Verify typing responsiveness, re-open the book, and restore a test snapshot. | | |
