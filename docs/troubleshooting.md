# Troubleshooting

| Symptom | What to check |
| --- | --- |
| The USB is missing from the boot menu | Check the image checksum, repeat the write on a spare USB drive, and select a 64-bit UEFI USB entry. Review the firmware requirements before changing settings. |
| Windows asks to format the USB | Dismiss the request. Look for the separate **WriterOS Data** volume for manuscripts. |
| Changes do not survive a reboot | Look for the **Saved** status and shut down from **File → Shut down**. Check whether you booted recovery or changed from the USB system to the internal installation, which uses different storage. |
| Save shows an I/O error | Keep a copy of recent text if possible, shut down safely, and try a known-good drive. Use the read-only recovery boot entry to copy existing work if the drive is unstable. |
| An export USB does not appear | Connect it before opening the destination dialog or choose **Refresh**. WriterOS looks for a writable FAT32, exFAT, or NTFS volume on a separate USB drive. |
| A file was replaced or a manuscript is damaged | Check **File → Version history** and your external ZIP backups. Copy existing files before restoring over them. |
| The editor cannot display a particular character | Try another font in **View**. The stored Unicode text may remain intact when the active font lacks a glyph. |
| A shell edit appears to conflict with WriterOS | Keep a copy of both versions if needed. Use **File → Reload** after deciding which on-disk changes you want to retain. |

Report the release number from **Help → About WriterOS**, the computer model, boot mode, the exact error, and steps to reproduce using a sample book. Remove personal text and identifying details from screenshots or logs. [Issue tracker](../../../issues)
