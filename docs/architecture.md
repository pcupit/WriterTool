# Architecture today

WriterOS boots an x86-64 UEFI disk image into a single C17 application. Buildroot 2025.02.20 consumes the checked-in `br2-external` tree. Linux 6.12.120 and GRUB2 EFI are built with the pinned configuration. BusyBox starts eudev and the WriterOS supervisor, which mounts the data volume and starts the graphical session.

| Area | Implementation |
| --- | --- |
| Build and image layout | `buildroot-external/` contains the defconfigs, package recipes, overlays, and image assembly. The GPT image has FAT32 EFI, read-only ext4 system, and editable NTFS data partitions. |
| Graphical session | LVGL 9.6.0 renders through DRM/KMS. libinput and eudev handle keyboards and pointing devices. The UI thread owns LVGL objects. |
| Application state | `app/src/model.c` and `validation.c` own book state and hierarchy. UI modules render that state and dispatch edit operations. cJSON handles storage parsing. |
| Persistence | `persistence.c` and `document.c` manage book and page files. The page writer handles background draft work. Safe saves use temporary files, flushing and atomic publication. |
| Search and export | PCRE2 implements regular expressions. C writes Markdown and HTML. A Python standard-library helper writes Word and ZIP files. |
| Command shell | The console broker runs Bash as an unprivileged user on a separate Linux virtual terminal. An LVGL DRM patch allows switching display ownership. |

The production kernel retains Unix-domain sockets and netlink device notifications for local device discovery. It has no IPv4 or IPv6 stack, network device support, or network services. The production build contains no desktop session, browser, X11, or Wayland.

Host tests cover the model, validation, file recovery, search, exports, and UI flows using a memory framebuffer. The production rendering and input paths are exercised in QEMU. [Test plan](../TEST_PLAN.md)

The [original architectural specification](../ARCHITECTURE.md) describes the first milestone. Current release decisions and subsequent changes are recorded in the [changelog](../CHANGELOG.md) and milestone notes.
