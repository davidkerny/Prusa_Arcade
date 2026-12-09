#!/usr/bin/env python3
"""Append the data pack (tools/make_data.py) to the firmware image.

platform/xbuddy/xbuddy.ld puts a 32-byte header ("DUKE3D-DATA-HDR!", pack format, length)
in the image, and the pack's address duke_data at the first 32-byte boundary after the
image (the image ends with .data's initial values). This fills in the header, pads to that
boundary, appends the pack and checks the whole fits the 1919 KB the Prusa bootloader gives
the firmware. (prusa_wolf3d's tools/attach_data.py, for this layout.)

  attach_data.py firmware.bin data.pack out.bin
"""
import re
import struct
import sys
from pathlib import Path

MAGIC = b"DUKE3D-DATA-HDR!"
PACK_MAGIC = b"DN3DPAK3"
PACK_FORMAT = 3
FLASH_LIMIT = 1919 * 1024


def main():
    if len(sys.argv) != 4:
        sys.exit(f"usage: {sys.argv[0]} firmware.bin data.pack out.bin")
    fw = bytearray(Path(sys.argv[1]).read_bytes())
    pack = Path(sys.argv[2]).read_bytes()
    if pack[:8] != PACK_MAGIC:
        sys.exit("not a data pack from tools/make_data.py")
    if not struct.unpack_from("<I", pack, 20)[0]:
        sys.exit("data pack without its flash cache (tools/make_data.py appends it)")
    pos = [m.start() for m in re.finditer(re.escape(MAGIC), fw) if m.start() % 32 == 0]
    if len(pos) != 1:
        sys.exit(f"data header found {len(pos)} times in the firmware image, want once")
    struct.pack_into("<II", fw, pos[0] + 16, PACK_FORMAT, len(pack))
    fw += bytes(-len(fw) % 32)  # duke_data = ALIGN(end of the image, 32)
    out = bytes(fw) + pack
    print(f"engine {len(fw)} B + data {len(pack)} B = {len(out)} B of {FLASH_LIMIT} B "
          f"({100 * len(out) / FLASH_LIMIT:.1f} %)")
    if len(out) > FLASH_LIMIT:
        sys.exit(f"ERROR: {len(out) - FLASH_LIMIT} B too big for the flash")
    Path(sys.argv[3]).write_bytes(out)


if __name__ == "__main__":
    main()
