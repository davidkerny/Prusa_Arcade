#!/usr/bin/env python3
"""Append the game data pack (tools/wolf_data.py) to the firmware image.

The firmware ends with a 32-byte header ("WOLF3D-DATA-HDR!", version, length), emitted by
platform/xbuddy/xbuddy.ld. This fills in version/length, appends the pack and checks the
result fits in the 1919 KB the Prusa bootloader gives the app. (prusa_doomed's
tools/attach_wad.py, for a data pack instead of a WAD.)

  attach_data.py firmware.bin wolf.pack out.bin
"""
import re
import struct
import sys
from pathlib import Path

MAGIC = b"WOLF3D-DATA-HDR!"
PACK_MAGIC = b"W3DPACK1"
FLASH_LIMIT = 1919 * 1024


def main():
    if len(sys.argv) != 4:
        sys.exit(f"usage: {sys.argv[0]} firmware.bin wolf.pack out.bin")
    fw = bytearray(Path(sys.argv[1]).read_bytes())
    pack = Path(sys.argv[2]).read_bytes()
    if pack[:8] != PACK_MAGIC:
        sys.exit("not a data pack from tools/wolf_data.py")
    pack_version = struct.unpack_from("<I", pack, 8)[0]

    pos = -1
    for m in re.finditer(re.escape(MAGIC), fw):
        if m.start() % 32 == 0:
            pos = m.start()
    if pos < 0:
        sys.exit("data header not found in firmware image")
    if pos + 32 != len(fw):
        print(f"note: dropping {len(fw) - pos - 32} bytes after the header")

    del fw[pos + 32:]
    struct.pack_into("<II", fw, pos + 16, pack_version, len(pack))
    out = bytes(fw) + pack
    used = len(out)
    print(f"engine {pos + 32} B + data {len(pack)} B = {used} B of {FLASH_LIMIT} B ({100 * used / FLASH_LIMIT:.1f} %)")
    if used > FLASH_LIMIT:
        sys.exit(f"ERROR: {used - FLASH_LIMIT} B too big for the flash. Leave out maps (MAPS=) or music (MUSIC=off).")
    Path(sys.argv[3]).write_bytes(out)


if __name__ == "__main__":
    main()
