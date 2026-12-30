# Try or install WriterOS

## Download and verify

Open [WriterTool Releases](../../../releases/latest) on GitHub and download the `WriterOS-v11.0.0-x86_64.img.xz` image and the matching `WriterOS-v11.0.0-SHA256SUMS.txt`. Release files use their own version in the name.

Verify the compressed file before extracting it. On Windows, open PowerShell in the download folder and run:

```powershell
Get-FileHash .\WriterOS-v11.0.0-x86_64.img.xz -Algorithm SHA256
```

On Linux, run:

```sh
sha256sum WriterOS-v11.0.0-x86_64.img.xz
```

Compare all the digits with the line for that image in the checksum file. Upper- and lowercase letters are equivalent. If the values differ, download the image again.

Extract the file using [7-Zip](https://www.7-zip.org/) on Windows, or use `xz -dk WriterOS-v11.0.0-x86_64.img.xz` on Linux. The resulting `.img` is the file to write to USB.

## Write a USB drive

> **This erases the selected USB drive.** Copy anything you need off it before proceeding. Use a spare drive of 1 GB or larger. Check the drive name and capacity before confirming.

Use [balenaEtcher](https://etcher.balena.io/) on Windows or Linux. Choose **Flash from file**, select the extracted `.img`, choose the spare USB drive, and start writing. Wait for validation to finish. On Linux, GNOME Disks also offers **Restore Disk Image** from the menu for the selected USB device.

If Windows offers to format a partition afterwards, dismiss that prompt. WriterOS has an EFI partition, a Linux system partition, and a separate Windows-readable volume called **WriterOS Data**.

## Boot from USB

Insert the USB before starting the computer. Open its one-time boot menu and choose the **UEFI** entry for the USB drive. On a ThinkPad, the one-time boot key is usually **F12**. Other computers use different keys. [Lenovo USB boot instructions](https://support.lenovo.com/us/en/solutions/ht118361-how-to-boot-from-a-usb-drive-thinkpad)

Choose **Try WriterOS from USB** or let the default start. Your existing internal operating system remains on its drive. Writing and settings persist on **WriterOS Data** on the boot USB. Create and confirm a local password when prompted, then save it somewhere safe. The first boot seeds example books when the writable library is empty. **File → Shut down** finishes pending writes before you remove the boot USB. [Start writing](user-guide.md)

WriterOS requires x86-64 and 64-bit UEFI. Legacy BIOS and 32-bit UEFI are unsupported. This image is unsigned and needs a firmware configuration that permits unsigned UEFI media. If the computer uses Secure Boot with encrypted internal storage, read its manufacturer’s guidance and keep the recovery key accessible before deciding whether to change firmware settings. [Microsoft BitLocker recovery guidance](https://support.microsoft.com/windows/find-your-bitlocker-recovery-key-6b71ad27-0b89-ea08-f143-056f5ab347d6)

## Optional whole-drive installation

> **Installing WriterOS erases the selected internal drive, including its existing operating system, recovery partitions, and personal files.** Use a dedicated computer or drive and verify your backup first.

1. Boot the WriterOS USB and choose **Install WriterOS on the internal drive**.
2. Check the displayed drive names and capacities. Enter the intended drive name. Press Enter on an empty prompt to cancel.
3. Type `ERASE` followed by a space and the displayed drive name to confirm. Wait for installation to complete.
4. Follow the shutdown prompt, remove the USB, then start the computer. Create a password for the installed system. It has its own **WriterOS Data** volume. Books on the USB stay on that USB until you export or copy them.

The boot menu also offers a recovery mode that opens the WriterOS Data volume read-only. [Troubleshooting](troubleshooting.md)

### Repair the boot entry of an existing installation

If the installer copied the system but reported that UEFI registration failed, try booting the internal drive from the ThinkPad’s **F12** menu with the USB removed. [Lenovo boot menu guidance](https://support.lenovo.com/us/en/solutions/ht118361-how-to-boot-from-a-usb-drive-thinkpad)

To repair registration, boot the WriterOS v15.1.1 or later USB and choose **Install WriterOS on the internal drive**. Enter the drive name shown by the installer, then enter `REPAIR` followed by a space and that same name. For example, if the installer lists `nvme0n1`, enter `REPAIR nvme0n1`. This verifies the existing boot files and updates firmware registration only. It reuses a matching WriterOS entry and removes duplicates for that EFI partition. Then shut down, remove the USB, and try booting the internal drive.
