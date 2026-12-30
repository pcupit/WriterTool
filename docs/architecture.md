# Architecture today

WriterOS boots an x86-64 UEFI disk image into a single C17 application. Buildroot 2025.02.20 consumes the checked-in `br2-external` tree. Linux 6.12.120 and GRUB2 EFI are built with the pinned configuration. BusyBox starts eudev and the WriterOS supervisor, which mounts the data volume and starts the graphical session.

| Area | Implementation |
| --- | --- |
| Build and image layout | `buildroot-external/` contains the defconfigs, package recipes, overlays, and image assembly. The GPT image has FAT32 EFI, read-only ext4 system, and editable NTFS data partitions. |
| Graphical session | LVGL 9.6.0 renders through DRM/KMS. libinput and eudev handle keyboards and pointing devices. The UI thread owns LVGL objects. |
| Application state | `app/src/model.c` and `validation.c` own book state and hierarchy. UI modules render that state and dispatch edit operations. cJSON handles storage parsing. |
| Persistence | `persistence.c` validates and loads complete books. The writer thread saves a copy of the current tree and text with temporary files, flushing and atomic publication. It checks the on-disk revision for external edits before saving. `document.c` reads legacy pages for conversion and validates UTF-8. |
| Search and export | PCRE2 implements regular expressions. C writes Markdown and HTML. A Python standard-library helper writes Word and ZIP files. |
| Command shell | The console broker runs Bash as an unprivileged user on a separate Linux virtual terminal. An LVGL DRM patch allows switching display ownership. |
| Local sign-in | The supervisor authenticates the single `writeros` account on the local virtual terminal. The password verifier lives on the data volume. The signed-in session supplies the Samba credential in root-owned temporary storage on an internal boot. |
| Local networking and file sharing | After local sign-in, the console broker starts the LAN controller on writable boot media. It uses wpa_supplicant for saved Wi-Fi and one BusyBox DHCP client per connected interface. The UI configures the controller over an owner-checked Unix socket. On an internal installation, Samba offers read-only Books and Exports and writable Incoming. |

The production kernel provides Unix-domain sockets, IPv4, and selected Ethernet and Wi-Fi drivers. The controller brings up Ethernet automatically on an internal installation and attempts a saved Wi-Fi connection when enabled. It ignores DHCP router and DNS options. Samba starts on request and binds to the available LAN addresses and loopback using SMB3 with required encryption. The production build uses direct DRM/KMS.

Host tests cover the model, validation, file recovery, search, exports, and UI flows using a memory framebuffer. The production rendering and input paths are exercised in QEMU. [Test plan](../TEST_PLAN.md)

The [original architectural specification](../ARCHITECTURE.md) describes the first milestone. Current release decisions and subsequent changes are recorded in the [changelog](../CHANGELOG.md) and milestone notes.
