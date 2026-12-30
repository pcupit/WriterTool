# Build WriterOS

## Host and prerequisites

Use an x86-64 Linux system. Ubuntu on WSL2 works on Windows. Keep the checkout, Buildroot output, download cache, and compiler cache on disk-backed Linux storage, for example under `~/src` in WSL. Open the finished image or copy it to Windows after the build. Check unfamiliar paths with `findmnt -T <path>`. Buildroot does not run directly in Windows PowerShell.

Plan for at least **35 GiB of free Linux filesystem space** and **8 GiB of available RAM** for a clean build. These are planning figures for the build host. Extra disk space is useful when retaining both the raw image and the source bundle. On a host with less memory, use fewer parallel jobs.

```sh
sudo apt update
sudo apt install build-essential bc binutils bzip2 ca-certificates cmake cpio curl e2fsprogs file \
  git gzip libncurses-dev patch perl python3 python3-jsonschema rsync sed tar \
  unzip wget xz-utils
```

For graphical QEMU on Ubuntu, also install `qemu-system-x86 qemu-system-gui ovmf`. Native Windows QEMU is another option for testing the finished image. On Windows, first install Ubuntu using `wsl --install -d Ubuntu` if needed, then run the Linux commands in Ubuntu. [Microsoft WSL installation guide](https://learn.microsoft.com/en-us/windows/wsl/install)

Copy the HTTPS URL from the **WriterTool** repository’s **Code** menu. Use it in `git clone <repository-URL>`, then run `cd WriterTool` and `git checkout v11.0.0` for that release. The repository has no Git submodules.

## Build and test

```sh
sh scripts/test-host.sh
sh scripts/build.sh --clean
sh scripts/audit-image.sh
```

The first build downloads the pinned sources and builds its cross-toolchain, kernel, userspace, application, and disk image. The application is built with the target toolchain. The host tests build their own native binaries with sanitizers and check the schema. Use `sh scripts/test-host.sh --ui` to add the LVGL memory-framebuffer checks. [Source versions and hashes](../versions.lock)

The script applies the production defconfig from `buildroot-external/configs`. `sh scripts/build.sh --dev --clean` selects the separate developer configuration with a serial console. Use the production configuration for public releases.

| Output | Location |
| --- | --- |
| Milestone 13 USB image | `out/release/WriterOS-M13-x86_64-UEFI.img` |
| Target application | `out/buildroot-output/target/usr/bin/writeros` |
| Kernel and partition images | `out/buildroot-output/images/` |
| Buildroot working configuration | `out/buildroot-output/.config` |
| Licence inventory and saved sources | `out/buildroot-output/legal-info/` |
| Host tests | `out/host-build-linux/` |
| Compressed GitHub release assets | `out/public-release/v11.0.0/` |

After a completed build, choose the shortest command that produces what you need:

| Command | Output |
| --- | --- |
| `sh scripts/build.sh --app-only` | Resynchronises and rebuilds the changed application sources and installs WriterOS into the existing target tree. Use this for a compile check. |
| `sh scripts/build.sh --app` | Rebuilds the application, then regenerates the bootable image and release metadata. Use this for QEMU or a new USB test image. |
| `sh scripts/build.sh --clean` | Builds the cross-toolchain, kernel, userspace, and image from a fresh Buildroot output directory. Use this for dependency or kernel changes and release verification. |

If you change the WriterOS Buildroot package recipe and need CMake reconfiguration, run `make -C out/buildroot-output writeros-app-reconfigure` before regenerating the image. If you remove or rename files and need to clear old staged application sources, use `make -C out/buildroot-output writeros-app-dirclean` followed by `sh scripts/build.sh --app`.

Both defconfigs enable ccache. The compiler cache lives in `~/.buildroot-ccache` by default and survives `--clean`. You can set `BR2_CCACHE_DIR` to another directory on the Linux filesystem. Check hit and miss counts with `make -C out/buildroot-output ccache-stats`. Use the same cache directory for the stats command if you override it. [Buildroot compiler cache and package rebuilds](https://buildroot.org/downloads/manual/manual.html)

Use `sh scripts/build.sh --jobs 2 --clean` if memory is constrained. To explore options after configuring, run `make -C out/buildroot-output menuconfig`. Record permanent changes in the corresponding checked-in defconfig or board configuration.

## QEMU

From Linux, run `sh scripts/run-qemu.sh` to boot a disposable copy of the Milestone 15 USB image. On Windows, run `pwsh -File .\scripts\run-qemu.ps1 .\out\release\WriterOS-M15-15.1.1-x86_64-UEFI.img -UsbBoot`. Both runners use OVMF without a virtual network adapter. Use a separate regular image file under `out/` for repeated tests that should persist changes. To test an internal NVMe installation in Windows QEMU, add `-InstallTarget` with a disposable image file and `-Nvme`. [Test plan](../TEST_PLAN.md)

The Windows QEMU launcher uses SDL for the visible window and requests 1680 × 1050. With `-Headless`, it uses 1280 × 720 to match the automated input test coordinates. [M13-01 verification](MILESTONE_13.md#m13-01--windows-qemu-display)

The Windows runner looks for installed QEMU and its firmware. It supports `-UsbBoot`, `-InstallTarget` for a disposable internal image, and `-SyncUsb` for a separate FAT32, exFAT, or NTFS test image. The Linux runner accepts `OVMF_CODE` and `OVMF_VARS` when firmware is installed elsewhere.

Use the [USB installation guide](installation.md) to write a release image to removable media. The repository scripts operate on regular image files.

## Troubleshoot the build

- **A host tool is missing.** Install the applicable package above, then rerun the command.
- **WSL reports PATH whitespace or permission errors.** Build from a Linux-native directory and use `env PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin sh scripts/build.sh`.
- **A download or hash check fails.** Retry with access to the listed upstream host or restore an exact verified cache. Build hashes are checked before sources are used. A corrupt archive should be replaced with a matching copy.
- **A build job is killed or the filesystem fills.** Check `free -h` and `df -h .`. Lower the number of jobs if needed. Keep the download cache for a clean retry.
- **QEMU opens its UEFI shell.** Confirm that the image is complete and that the OVMF code and variables files are a matching pair. Use the USB runner default.
