# WriterOS 10.0.1

The release image is `out/release/WriterOS-M10-10.0.1-x86_64-UEFI.img`. The five-second default boots from USB. Internal-drive installation and read-only recovery are available from the same boot menu.

## Pomodoro and menu bar

Open a book to use Pomodoro. **F5** starts one focus period followed by one break. A bell sounds at the end of each period. After the break, press **F5** to start a new cycle. Closing the book stops the timer immediately. The top menu bar stays fixed when you drag across its blank area.

## Export a book to USB

Close the book to return to the library, select a book, and choose **Book → Export book ZIP to USB**. Select the drive, then choose **Export to USB**. WriterOS writes a new archive to the top folder of the drive. The filename uses the book folder name, the appliance date, and an incrementing number for that date, such as `BigTestBook-2026-12-16-001.zip`. The ZIP includes the book manifest, page files, and snapshots stored in that book folder. Choose **Eject USB** and wait for the confirmation before unplugging it.

## Command shell

Open **Tools → Command shell** or press **Ctrl+F12**. Under **Tools → Command shell shortcut**, you can choose **Ctrl+F9**, **Ctrl+F11**, or **Ctrl+F12**. The choice persists across reboots.

The shell uses Linux VT2 and runs Bash as the unprivileged `writeros` user. Python 3 and common BusyBox utilities are available. Type `exit` or press **Alt+F1** to end the terminal session and return to the open book or library. WriterOS flushes pending edits before entering the terminal and keeps the current view and undo history in memory. The Pomodoro countdown pauses while the terminal is active.

If the open manuscript changed while you were in the terminal, WriterOS makes the view read-only and displays a message. **File → Reload** loads the updated manuscript and makes the book editable again on writable storage.

### Display handoff

The pinned LVGL DRM backend now drains its pending page flip, releases DRM master, and pauses refresh before handing the console to the kernel. On return it reclaims DRM master and performs a full modeset on the same LVGL display. Libinput suspends and reopens its devices across the switch. A small privileged broker handles the two VTs and launches the graphical app and Bash under the WriterOS account. Both the kernel network policy and the absence of network services are retained. [Linux DRM master](https://www.kernel.org/doc/html/v6.12/gpu/drm-uapi.html#primary-nodes-drm-master-and-authentication) · [Linux VT ioctls](https://man7.org/linux/man-pages/man2/ioctl_vt.2.html)

## ThinkPad 11e checklist

- Boot with the USB default and verify **10.0.1**. In a test book, drag the blank space in the menu bar up and down and check its position.
- Run a one-minute focus plus one-minute break. Listen for both bells and confirm that the timer stops after the break. Start again, close the book, and check that the menu and countdown disappear.
- Export BigTestBook twice to a Windows-readable USB drive. Record the time from Export to completion and from Eject to confirmation. In Windows, check the two sequential filenames and open both ZIPs.
- In a test manuscript, select some text and scroll before opening the shell. Run `id` and `python3 -c 'print(6 * 7)'`. Return with `exit`, then repeat with **Alt+F1**. Check that display, keyboard, pointer, cursor, scroll, selection, and undo still work.
- Set a different shell shortcut, shut down normally, and check it after reboot. Make an external page-file edit in a disposable book during a shell session. Confirm that WriterOS asks for a reload and preserves the external edit.

Record the boot mode, USB filesystem, speaker result, export and eject timings, and any differences in the console handoff.

## Verification · 16 December 2026

- The production image is 739,266,560 bytes. Its SHA-256 is `f62bd22273457b76b08620cd32d6073af60155d37749a7ce2069f58b0ab394e4`. Both GPT tables and the production desktop and network audit passed. The Ubuntu WSL2 build used Buildroot 2025.02.20, Linux 6.12.120, LVGL 9.6.0, Bash 5.2.37, and Python 3.12.16. [Build record and source hashes](../out/release/WriterOS-M10-10.0.1-x86_64-UEFI.build.txt)
- The Ubuntu sanitizer, schema, and framebuffer tests passed. Windows CTest passed at all four framebuffer resolutions. [Ubuntu log](../out/m10r2-host.log) · [Windows log](../out/m10r2-host-windows.log)
- QEMU 11.1.0 booted with UEFI and networking disabled. The default USB boot reached input after 15.53 seconds in the shell test. The installed virtual SATA disk booted without the USB and reached input after 8.88 seconds. [Boot menu](../out/test-evidence/m10r2-installer-4bbdd90a/install/default-boot-menu.png) · [Installer test](../out/m10r2-installer-release.log)
- QEMU verified repeat entry from the menu and keyboard, Python under UID 100, and return through `exit`, **Alt+F1**, and forced shell termination. The scrolled page and selected text were visible at the same position after return, and undo, the keyboard, and the pointer worked. An external page edit survived Save and Reload. The configured **Ctrl+F9** shortcut worked after reboot. [Returned selection](../out/test-evidence/m10r2-shell-553751bd/terminal/returned-selection.png) · [External edit alert](../out/test-evidence/m10r2-shell-553751bd/terminal/external-edit-blocked.png)
- BigTestBook exported twice to a FAT32 image in 3.598 and 3.327 seconds. Eject completed 0.254 seconds after it was requested. Both numbered archives passed CRC checks and held all 800 pages and 200,000 words. [Export test](../out/m10r2-zip-release.log)
- The menu-bar screenshots before and after a drag were identical. QEMU captured both bells during a one-minute focus period and one-minute break, then showed an idle timer. Closing the book while a new cycle was active hid the Pomodoro menu and countdown. [Timer and menu test](../out/m10r2-timer-release.log) · [Audio recording](../out/test-evidence/m10r2-timer-72ec81ff/timer/bells.wav)
- ThinkPad 11e hardware testing is pending.
