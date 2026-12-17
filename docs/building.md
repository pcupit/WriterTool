# Build WriterOS

## Host and prerequisites

Use an x86-64 Linux system. Ubuntu on WSL2 works on Windows. Keep the checkout and build output on a Linux filesystem, for example under `~/src` in WSL, so permissions, symbolic links, and filenames behave correctly. Buildroot does not run directly in Windows PowerShell.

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
| Raw testable USB image | `out/release/WriterOS-M11-x86_64-UEFI.img` |
| Target application | `out/buildroot-output/target/usr/bin/writeros` |
| Kernel and partition images | `out/buildroot-output/images/` |
| Buildroot working configuration | `out/buildroot-output/.config` |
| Licence inventory and saved sources | `out/buildroot-output/legal-info/` |
| Host tests | `out/host-build-linux/` |
| Compressed GitHub release assets | `out/public-release/v11.0.0/` |

After changing the application, run `sh scripts/build.sh --app` to resynchronise its local package and regenerate the image with the existing toolchain. Use `--clean` after changing a package or kernel pin or to verify a tagged source release. Use `sh scripts/build.sh --jobs 2 --clean` if memory is constrained. To explore options after configuring, run `make -C out/buildroot-output menuconfig`. Record permanent changes in the corresponding checked-in defconfig or board configuration.

## QEMU

From Linux, run `sh scripts/run-qemu.sh` to boot a disposable USB copy. On Windows, run `.\scripts\run-qemu.ps1` in PowerShell from a clone with the raw build image in `out/release`. The runners use OVMF and explicitly disable networking. Use a separate regular image file under `out/` for repeated tests that should persist changes. [Test plan](../TEST_PLAN.md)

The Windows runner looks for installed QEMU and its firmware. It supports `-UsbBoot`, `-InstallTarget` for a disposable internal image, and `-SyncUsb` for a separate FAT32, exFAT, or NTFS test image. The Linux runner accepts `OVMF_CODE` and `OVMF_VARS` when firmware is installed elsewhere.

Use the [USB installation guide](installation.md) to write a release image to removable media. The repository scripts operate on regular image files.

## Troubleshoot the build

- **A host tool is missing.** Install the applicable package above, then rerun the command.
- **WSL reports PATH whitespace or permission errors.** Build from a Linux-native directory and use `env PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin sh scripts/build.sh`.
- **A download or hash check fails.** Retry with access to the listed upstream host or restore an exact verified cache. Build hashes are checked before sources are used. A corrupt archive should be replaced with a matching copy.
- **A build job is killed or the filesystem fills.** Check `free -h` and `df -h .`. Lower the number of jobs if needed. Keep the download cache for a clean retry.
- **QEMU opens its UEFI shell.** Confirm that the image is complete and that the OVMF code and variables files are a matching pair. Use the USB runner default.
