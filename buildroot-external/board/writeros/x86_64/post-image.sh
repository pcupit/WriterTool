#!/bin/sh
set -eu

board_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
"$HOST_DIR/bin/python3" - "$board_dir/genimage.cfg" "$BINARIES_DIR" "$TARGET_DIR" <<'PY'
from pathlib import Path
import re
import sys
import uuid

template, images, target = map(Path, sys.argv[1:])
release = (target / 'usr/share/writeros/version').read_text(encoding='ascii').strip()
if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', release):
    raise SystemExit('Invalid WriterOS release number')
variant = (target / 'etc/hostname').read_text(encoding='ascii').strip()
ids = {role: uuid.uuid5(uuid.NAMESPACE_URL, f'writeros:{release}:{variant}:{role}')
       for role in ('DISK', 'ESP', 'ROOT', 'DATA')}
layout = template.read_text(encoding='ascii')
for role, identifier in ids.items():
    layout = layout.replace(f'@{role}_UUID@', str(identifier))
(images / 'genimage.cfg').write_text(layout, encoding='ascii')
(images / 'efi-part/EFI/BOOT/writeros.cfg').write_text(
    f'set writeros_release={release}\nset writeros_root={ids["ROOT"]}\nset writeros_usb=yes\n', encoding='ascii')
PY
data_image="$BINARIES_DIR/writeros-data.ntfs"
if [ -L "$data_image" ] || { [ -e "$data_image" ] && [ ! -f "$data_image" ]; }; then
    echo "WriterOS: project image path must be a regular file" >&2
    exit 1
fi
rm -f -- "$data_image"
truncate -s 256M -- "$data_image"
"$HOST_DIR/sbin/mkntfs" -F -Q -q -T -s 512 -p 919552 -L 'WriterOS Data' "$data_image"
"$HOST_DIR/sbin/ntfslabel" --new-serial=a42113789bc83af4 "$data_image"
support/scripts/genimage.sh -c "$BINARIES_DIR/genimage.cfg"

