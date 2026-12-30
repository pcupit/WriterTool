# Milestone 14 — Wi-Fi hotspot and book transfers

This page records WriterOS 14.0.x. The hotspot and its test scripts belong to that release. See [Milestone 15](MILESTONE_15.md) for wired sharing.

Search for a requirement ID in `app`, `buildroot-external`, `scripts`, or `docs` to find the linked implementation and checks. [Development guide](developing.md#connect-requirements-to-code-and-tests)

### M14-01 — Start and stop a local hotspot

Open **Tools → Book Sharing**. WriterOS creates a password-protected 2.4 GHz access point on a supported adapter, gives a connected device a local IP address, and displays the Wi-Fi credentials, the website address, and a separate browser password. Sharing is activated explicitly and stops at shutdown. The QEMU runners stay disconnected from host networks.

The image includes drivers and selected firmware for Intel iwlwifi and Atheros ath9k devices. WriterOS 14.0.1 adds the Intel Wireless-AC 9260 firmware for ThinkPad 11e PCI device `8086:2526`. WriterOS 14.0.2 adds `modprobe`, which the kernel calls to load the Intel driver's companion module (`iwlmvm` on that adapter). Channel 1 is used for the hotspot. The checklist below records the physical test on 14.0.3.

WriterOS 14.0.3 places the `hostapd_cli` client socket in writable runtime storage because the system partition is read-only. If access-point startup fails, the Book Sharing panel includes a reason from `hostapd` when available.

### M14-02 — Download the open book

Start sharing with the book open. The service prepares a saved copy and offers Word, Markdown, HTML, and ZIP using the application's existing exporters. To share another book or a newer version, stop sharing and start it again. Start sharing from the library for uploads only.

### M14-03 — Import a WriterOS ZIP

The website accepts a WriterOS ZIP up to 48 MiB compressed and 96 MiB extracted. An accepted book appears as a separate library entry, preserving its structure, text, and snapshots. Imported snapshots refer to the new book ID. Multiple uploads of the same book get separate folders.

## QEMU transfer test

Boot a disposable copy of the USB image and attach a separate virtual USB image containing `app/tests/test_book_sharing.py`. Use `-SyncUsb` with the Windows runner. Open **Tools → Command shell** and run `python3 /run/writeros-usb/<device>/test_book_sharing.py --library /data/Books`, using the mounted device name. The test uses the installed HTTP service and exporter on guest loopback and writes synthetic books to the disposable image.

Copy `app/tests/test_hotspot_control.py` onto the same virtual USB drive and run it with `python3`. It exercises the installed `hostapd_cli` against a simulated status socket on WriterOS's read-only system. The ThinkPad checklist exercises the real Wi-Fi radio.

## ThinkPad 11e checklist

| Check | Pass / issue |
| --- | --- |
| Boot from USB and open a sample book. | |
| Start Book Sharing. Record the Wi-Fi adapter model if known. | Pass on 14.0.3 with Intel Wireless-AC 9260 (`8086:2526`). |
| Connect a second device and open the displayed Book Sharing address. | Pass on 14.0.3 with a phone. |
| Verify the second device stays connected when it reports that the hotspot has no internet access. | |
| Download all four formats. Open the Word file and read a page. | |
| Upload the ZIP. Open the imported copy from Books and verify a page and a saved snapshot. | |
| Stop sharing and verify the hotspot goes away. Start it again and confirm the new credentials work. | |
| Shut down while sharing. Reboot and verify the hotspot starts only when requested and the imported book remains available. | |
