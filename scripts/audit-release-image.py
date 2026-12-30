#!/usr/bin/env python3
"""Inspect an unbooted raw WriterOS image using read-only filesystem tools."""

import argparse
import binascii
import hashlib
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys
import tempfile


# Public, fixed test vectors from GnuTLS 3.8.13 lib/crypto-selftests-pk.c.
GNUTLS_SELFTEST_KEYS = {
    "5a09eb5df3674472eda0077d83cbccef72692c3d052ab393368ac57295439c58",
    "7c4c63ee462e0e700cd9e29c8e0f730b3f1b484c4abdd83f1e69fcd477c061fa",
    "91ea1699ff6b1a34b4a1d500a9c75a808441e47b9ea68da6fb0195e01ce1dc61",
    "d039c8119a029ab9f9c83c04d67002d887b6bc6026c4264402ab27cdf24cf138",
    "fed7079dd4491609e4c996e232f366ac434fa4cc9df19df363391d079d470964",
}
PRIVATE_KEY = re.compile(
    rb"-----BEGIN ((?:RSA |EC |OPENSSH |DSA |ENCRYPTED )?PRIVATE KEY)-----\r?\n[A-Za-z0-9+/]{24}"
)


def has_unexpected_private_key(relative, payload):
    for match in PRIVATE_KEY.finditer(payload):
        if relative != "usr/lib/libgnutls.so.30.42.0":
            return True
        end_marker = b"-----END " + match[1] + b"-----"
        end = payload.find(end_marker, match.end())
        if end < 0:
            return True
        fingerprint = hashlib.sha256(payload[match.start():end + len(end_marker)]).hexdigest()
        if fingerprint not in GNUTLS_SELFTEST_KEYS:
            return True
    return False


def gpt(disk, lba):
    disk.seek(lba * 512)
    header = bytearray(disk.read(512))
    if header[:8] != b"EFI PART":
        raise ValueError("GPT signature is missing")
    size, crc = struct.unpack_from("<II", header, 12)
    if not 92 <= size <= 512:
        raise ValueError("Invalid GPT header length")
    header[16:20] = b"\0" * 4
    if binascii.crc32(header[:size]) != crc:
        raise ValueError("GPT header checksum failed")
    actual, alternate = struct.unpack_from("<QQ", header, 24)
    if actual != lba:
        raise ValueError("Unexpected GPT header position")
    start, count, length, crc = struct.unpack_from("<QIII", header, 72)
    if (count, length) != (128, 128):
        raise ValueError("Unexpected WriterOS GPT table format")
    disk.seek(start * 512)
    table = disk.read(count * length)
    if binascii.crc32(table) != crc:
        raise ValueError("GPT table checksum failed")
    return alternate, table


def extract(disk, table, work):
    expected = {"WRITEROS_ESP", "WRITEROS_ROOT", "WRITEROS_DATA"}
    segments = {}
    for offset in range(0, len(table), 128):
        row = table[offset:offset + 128]
        if row[:16] == bytes(16):
            continue
        name = row[56:128].decode("utf-16-le").rstrip("\0")
        if name not in expected or name in segments:
            raise ValueError("Unexpected or duplicate GPT partition")
        first, last = struct.unpack_from("<QQ", row, 32)
        if not 34 <= first <= last < os.fstat(disk.fileno()).st_size // 512 - 33:
            raise ValueError(f"Invalid bounds for {name}")
        path = work / name
        with path.open("xb") as output:
            disk.seek(first * 512)
            remaining = (last - first + 1) * 512
            while remaining:
                block = disk.read(min(1024 * 1024, remaining))
                if not block:
                    raise ValueError(f"Truncated {name} partition")
                output.write(block)
                remaining -= len(block)
        segments[name] = path
    if segments.keys() != expected:
        raise ValueError("A WriterOS partition is missing")
    return segments


def run(*command):
    return subprocess.check_output(command, text=True)


def inspect_partitions(parts, work, markers, host_tools, kernel_extractor):
    if host_tools:
        ntfsls = str(host_tools / "bin/ntfsls")
        mdir = str(host_tools / "bin/mdir")
        mcopy = str(host_tools / "bin/mcopy")
    else:
        ntfsls, mdir, mcopy = "ntfsls", "mdir", "mcopy"

    data_entries = sorted(run(ntfsls, "-a", str(parts["WRITEROS_DATA"])).splitlines())
    if any(entry.strip() not in {"", ".", ".."} for entry in data_entries):
        raise ValueError("The unbooted data partition contains user files")
    print("Unbooted data partition is empty")

    fat_entries = run(mdir, "-b", "-s", "-i", str(parts["WRITEROS_ESP"]), "::/")
    expected = {
        "/efi/", "/efi/boot/", "/efi/boot/bootx64.efi",
        "/efi/boot/grub.cfg", "/efi/boot/writeros.cfg", "/bzimage",
    }
    listed = {item.strip().removeprefix("::").lower() for item in fat_entries.splitlines()}
    if listed != expected:
        raise ValueError(f"Unexpected EFI entries: {listed ^ expected}")
    if markers:
        firmware_files = parts["WRITEROS_ESP"].read_bytes().lower()
        if any(marker in firmware_files for marker in markers):
            raise ValueError("Private build identifier detected in the EFI filesystem")
    print("EFI partition contains only the expected loader, configuration, and kernel")
    if kernel_extractor:
        kernel = work / "bzImage"
        subprocess.run([mcopy, "-i", parts["WRITEROS_ESP"], "::/bzImage", kernel], check=True)
        decoded = subprocess.check_output(["sh", kernel_extractor, kernel]).lower()
        if any(marker in decoded for marker in markers):
            raise ValueError("Private build identifier detected in the decompressed kernel")
        print("Decompressed kernel checked for private build identifiers")

    root = work / "root"
    root.mkdir()
    dumped = subprocess.run(["debugfs", "-R", f"rdump / {root}", parts["WRITEROS_ROOT"]],
                            capture_output=True, text=True, check=True)
    errors = [line for line in dumped.stderr.splitlines()
              if not line.startswith("debugfs ") and "Operation not permitted while changing ownership" not in line]
    if errors:
        raise ValueError("System extraction failed: " + errors[0])
    shadow = (root / "etc/shadow").read_text()
    for line in shadow.splitlines():
        account, password, *_ = line.split(":")
        if not password.startswith(("!", "*")):
            raise ValueError(f"Unlocked account or embedded password hash: {account}")
    for config in ("etc/hostname", "etc/inittab", "usr/share/writeros/version", "usr/bin/writeros"):
        if not (root / config).is_file():
            raise ValueError(f"Missing system file {config}")
    if re.search(r"^[^#\n]*\b(?:[am]?getty|sshd|telnetd)\b", (root / "etc/inittab").read_text(), re.MULTILINE):
        raise ValueError("Production inittab starts an interactive login service")
    for name in ("data", "home/writeros", "root", "tmp", "var/tmp"):
        folder = root / name
        if folder.is_dir() and not folder.is_symlink() and any(folder.iterdir()):
            raise ValueError(f"Unexpected contents in {name}")
    private_path = re.compile(r"(?:^|/)(?:\.ssh|\.bash_history|\.ash_history|\.python_history|\.netrc|\.git-credentials)(?:/|$)")
    regular_files = 0
    for path in root.rglob("*"):
        relative = path.relative_to(root).as_posix()
        if private_path.search(relative):
            raise ValueError(f"Private configuration or history: {relative}")
        if not stat.S_ISREG(path.lstat().st_mode):
            continue
        regular_files += 1
        payload = path.read_bytes()
        if has_unexpected_private_key(relative, payload) or any(marker in payload.lower() for marker in markers):
            raise ValueError(f"Private key or build identifier detected in {relative}")
    print(f"Inspected {regular_files} regular system files. All account password fields are locked.")
    project = Path(__file__).resolve().parents[1]
    share = root / "usr/share/writeros"
    if (share / "sample-book.json").read_bytes() != (project / "sample/book.json").read_bytes():
        raise ValueError("The shipped sample book differs from the source sample")
    generated = work / "expected-book"
    subprocess.run([sys.executable, project / "scripts/generate-bigtestbook.py", generated], check=True)
    bundled = share / "BigTestBook"
    expected_files = {file.relative_to(generated) for file in generated.rglob("*") if file.is_file()}
    actual_files = {file.relative_to(bundled) for file in bundled.rglob("*") if file.is_file()}
    if actual_files != expected_files or any((bundled / file).read_bytes() != (generated / file).read_bytes()
                                              for file in expected_files):
        raise ValueError("The shipped BigTestBook differs from the generated fixture")
    for filename in ("WriterOS-MIT.txt", "LVGL-MIT.txt", "Montserrat-OFL.txt", "FontAwesome5-LICENSE.txt",
                     "DejaVu-LICENSE.txt", "Literata-OFL.txt", "SourceSerif4-OFL.txt"):
        if not (share / "licenses" / filename).is_file():
            raise ValueError(f"Missing in-image licence notice {filename}")
    print("Shipped books match the committed sample and deterministic 200,000-word fixture")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--host-tools", type=Path, help="Buildroot host directory with ntfsls and mdir")
    parser.add_argument("--kernel-extractor", type=Path, help="Linux scripts/extract-vmlinux for the built kernel")
    parser.add_argument("--private-marker", action="append", default=[], help="Additional identifier forbidden in the image")
    args = parser.parse_args()
    if args.image.is_symlink() or not args.image.is_file():
        parser.error("the image must be a regular file")
    markers = [marker.lower().encode() for marker in args.private_marker if marker]
    with args.image.open("rb") as disk, tempfile.TemporaryDirectory(prefix="writeros-image-audit-") as temporary:
        work = Path(temporary)
        last_lba = os.fstat(disk.fileno()).st_size // 512 - 1
        alternate, primary = gpt(disk, 1)
        origin, backup = gpt(disk, last_lba)
        if alternate != last_lba or origin != 1 or backup != primary:
            raise ValueError("Primary and backup GPT tables disagree")
        inspect_partitions(extract(disk, primary, work), work, markers, args.host_tools, args.kernel_extractor)


if __name__ == "__main__":
    main()
