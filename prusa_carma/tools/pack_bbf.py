#!/usr/bin/env python3
"""Pack a prusa_carma image into unsigned .bbf files for the Prusa bootloader (prusa_duke3d's
pack_bbf.py with this folder's names).

Format as in Prusa-Firmware-Buddy utils/pack_fw.py (BBF version 2):
  [64 B signature = zeros][32 B SHA-256 of header+image][480 B header][image]
Header: u32 image length, version (major, minor, patch, u16 build, char[5] prerelease),
        u8 board (0), u8 printer type, u8 bbf version (2), u8 subversion, u8 version, 461 x 0.

Unsigned firmware is only accepted after the "appendix" on the xBuddy / XLBuddy board was
broken off. The version (from the file VERSION) stays below 1.0 on purpose, so every
official firmware counts as newer: going back is then an ordinary upgrade in the bootloader.

  python3 tools/pack_bbf.py build/demo-xbuddy.bin outdir 0.0.2 -renderdemo mk4 mk3.5 coreone coreonel
  python3 tools/pack_bbf.py build/demo-xl.bin outdir 0.0.2 -renderdemo xl
      -> outdir/prusa_carma-<printer>-0.0.2-renderdemo.bbf
"""
import hashlib
import sys
from pathlib import Path

# name: (printer type, version, subversion) from Prusa-Firmware-Buddy CMakeLists.txt
# The bootloader refuses a .bbf whose printer doesn't match, so an image can only land on
# the printer it was built for (the xBuddy image on the first four, the XLBuddy one on xl).
PRINTERS = {
    "mk4": (1, 4, 0),       # MK4, MK4S, MK3.9, MK3.9S (same firmware)       xBuddy
    "mk3.5": (1, 3, 5),     # MK3.5, MK3.5S                                  xBuddy
    "coreone": (7, 1, 0),   # CORE One                                       xBuddy
    "coreonel": (8, 1, 0),  # CORE One L                                     xBuddy
    "xl": (3, 1, 0),        # XL, one or more toolheads                      XLBuddy
}

BUILD = 1
PRERELEASE = b"carma"


def parse_version(text):
    parts = text.strip().split(".")
    if len(parts) != 3 or not all(p.isdigit() and int(p) < 256 for p in parts) or int(parts[0]) >= 1:
        sys.exit(f"pack_bbf: version {text!r}: want 0.<minor>.<patch>, below every official firmware")
    return tuple(int(p) for p in parts)


def pack(image: bytes, ptype: int, pver: int, psub: int, version) -> bytes:
    hdr = len(image).to_bytes(4, "little")
    hdr += bytes(version) + BUILD.to_bytes(2, "little") + PRERELEASE.ljust(5, b"\0")
    hdr += bytes([0, ptype, 2, psub, pver])
    hdr += bytes(461)
    assert len(hdr) == 480
    body = hdr + image
    return bytes(64) + hashlib.sha256(body).digest() + body


def main():
    if len(sys.argv) < 6:
        sys.exit(f"usage: {sys.argv[0]} image.bin outdir version suffix printer... ({', '.join(PRINTERS)})")
    image = Path(sys.argv[1]).read_bytes()
    out = Path(sys.argv[2])
    version = parse_version(sys.argv[3])
    suffix = sys.argv[4] if sys.argv[4] != "-" else ""
    names = sys.argv[5:]
    for name in names:
        if name not in PRINTERS:
            sys.exit(f"pack_bbf: unknown printer {name!r}, want one of {', '.join(PRINTERS)}")
    vtext = ".".join(map(str, version))
    out.mkdir(parents=True, exist_ok=True)
    for name in names:
        t, v, s = PRINTERS[name]
        p = out / f"prusa_carma-{name}-{vtext}{suffix}.bbf"
        p.write_bytes(pack(image, t, v, s, version))
        print(f"{p}  (firmware {vtext}; printer type {t}, version {v}, subversion {s})")


if __name__ == "__main__":
    main()
