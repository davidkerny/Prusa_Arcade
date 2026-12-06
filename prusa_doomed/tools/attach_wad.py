#!/usr/bin/env python3
"""Append a processed WAD (tools/gba_wad.py) to the Doom firmware image.

The firmware ends with a 32-byte header ("GBADOOM-IWAD-HDR", version, length),
emitted by platform/xbuddy/xbuddy.ld. This fills in version/length, appends the
WAD and checks the result fits in the 1919 KB the Prusa bootloader gives the app.
Same job as GBADoom's GbaWadUtil -rom.
"""
import re
import struct
import sys
from pathlib import Path

MAGIC = b"GBADOOM-IWAD-HDR"
FLASH_LIMIT = 1919 * 1024
ROOT = Path(__file__).resolve().parent.parent


def iwad_version():
    text = (ROOT / "engine/include/doom_iwad.h").read_text()
    m = re.search(r"#define\s+DOOM_IWAD_VERSION\s+(\d+)", text)
    if not m:
        sys.exit("DOOM_IWAD_VERSION not found in engine/include/doom_iwad.h")
    return int(m.group(1))


def main():
    if len(sys.argv) != 4:
        sys.exit(f"usage: {sys.argv[0]} firmware.bin processed.wad out.bin")
    fw = bytearray(Path(sys.argv[1]).read_bytes())
    wad = Path(sys.argv[2]).read_bytes()
    if wad[:4] not in (b"IWAD", b"PWAD"):
        sys.exit("not a WAD file")

    pos = -1
    for m in re.finditer(re.escape(MAGIC), fw):
        if m.start() % 32 == 0:
            pos = m.start()
    if pos < 0:
        sys.exit("IWAD header not found in firmware image")
    if pos + 32 != len(fw):
        print(f"note: dropping {len(fw) - pos - 32} bytes after the header")

    del fw[pos + 32:]
    struct.pack_into("<II", fw, pos + 16, iwad_version(), len(wad))
    out = bytes(fw) + wad
    used = len(out)
    print(f"engine {pos + 32} B + WAD {len(wad)} B = {used} B of {FLASH_LIMIT} B ({100 * used / FLASH_LIMIT:.1f} %)")
    if used > FLASH_LIMIT:
        sys.exit(f"ERROR: {used - FLASH_LIMIT} B too big for the flash. Use fewer maps (tools/strip_wad.py).")
    Path(sys.argv[3]).write_bytes(out)


if __name__ == "__main__":
    main()
