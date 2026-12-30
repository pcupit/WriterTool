# Hardware compatibility

## Requirements

Use a 64-bit Intel or AMD PC with 64-bit UEFI, a display supported by the Linux DRM drivers in the image, a keyboard, and a USB port. Use a display of at least 1024×600 for the intended layout. A machine with 2 GiB of RAM is a reasonable starting point. A minimum RAM figure on physical hardware has not been established. The published VM successfully boots with 1 GiB assigned.

Use a USB drive of at least 1 GB. The raw image is 705 MiB, including the data volume. Installation requires an eligible internal drive of at least 1 GiB and uses the whole drive. The shipped bootloader is unsigned. Legacy BIOS, 32-bit UEFI, ARM, and Secure Boot validation are outside this image’s supported configurations.

| Evidence | Result |
| --- | --- |
| Lenovo ThinkPad 11e, physical machine | The owner reported that the Milestone 7 checklist passed and that earlier 7.x and 8.0.1 images booted and installed successfully. The exact generation and firmware revision were not recorded. |
| WriterOS 14.0.3, Lenovo ThinkPad 11e with Intel Wireless-AC 9260 (`8086:2526`) | The owner confirmed that the hotspot started and that a phone connected and opened Book Sharing. [Milestone 14 checklist](MILESTONE_14.md#thinkpad-11e-checklist) |
| WriterOS 11.0.0, QEMU | Windows QEMU 11.1.0 with OVMF, Q35/TCG, Virtio GPU at 1280×720, emulated USB keyboard and tablet. The milestone image booted from USB and installed to a virtual SATA drive. GRUB to initialized input was about 11.5–12.9 seconds from USB and 10.1 seconds from the installed image in that test. |
| Large book, QEMU | The generated 800-page, 200,000-word BigTestBook exported to ZIP in 3.8 seconds and to Word in 4.7 seconds in the milestone test. These are emulator measurements. |
| Other computers | Similar x86-64 UEFI machines with compatible storage, DRM, and input devices are candidates for testing. Graphics, touchpad, audio, lid handling, and storage compatibility vary. |
| Known unsupported setups | Legacy BIOS, 32-bit UEFI, ARM and Apple Silicon, and a firmware policy that requires signed boot media for this image. |

The kernel configuration includes Intel i915 and a Virtio GPU configuration for QEMU. Check the live USB before relying on a laptop’s display, keyboard, touchpad, speakers, or storage. Physical peak memory use and current-release hardware boot timings have not been measured reliably. [ThinkPad 11e checklist](MILESTONE_11.md#thinkpad-11e-checklist)

Milestone 15 uses Ethernet for optional sharing from an internal installation. The production configuration targets Intel e1000e, Realtek r8169, and USB Ethernet with CDC Ethernet or RTL8152. Test the specific adapter, the router’s DHCP response, and a Windows SMB client with the [Milestone 15 checklist](MILESTONE_15.md#thinkpad-11e-checklist).
