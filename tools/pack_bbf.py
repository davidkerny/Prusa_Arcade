#!/usr/bin/env python3
"""Pack the Doom image into unsigned .bbf files for the Prusa bootloader.

Format as in Prusa-Firmware-Buddy utils/pack_fw.py (BBF version 2):
  [64 B signature = zeros][32 B SHA-256 of header+image][480 B header][image]
Header: u32 image length, version (major, minor, patch, u16 build, char[5] prerelease),
        u8 board (0), u8 printer type, u8 bbf version (2), u8 subversion, u8 version, 461 x 0.

Unsigned firmware is only accepted after the "appendix" on the xBuddy board was broken off.
The version is deliberately tiny (0.0.1) so every official firmware counts as newer:
going back is then an ordinary upgrade in the bootloader.
"""
import hashlib
import sys
from pathlib import Path

# name: (printer type, version, subversion) from Prusa-Firmware-Buddy CMakeLists.txt
PRINTERS = {
    "mk4": (1, 4, 0),       # MK4, MK4S, MK3.9, MK3.9S (same firmware)
    "mk3.5": (1, 3, 5),     # MK3.5, MK3.5S
    "coreone": (7, 1, 0),   # CORE One
    "coreonel": (8, 1, 0),  # CORE One L
}

VERSION = (0, 0, 1)
BUILD = 1
PRERELEASE = b"doom"


def pack(image: bytes, ptype: int, pver: int, psub: int) -> bytes:
    hdr = len(image).to_bytes(4, "little")
    hdr += bytes(VERSION) + BUILD.to_bytes(2, "little") + PRERELEASE.ljust(5, b"\0")
    hdr += bytes([0, ptype, 2, psub, pver])
    hdr += bytes(461)
    assert len(hdr) == 480
    body = hdr + image
    return bytes(64) + hashlib.sha256(body).digest() + body


def main():
    if len(sys.argv) != 3:
        sys.exit(f"usage: {sys.argv[0]} image.bin outdir")
    image = Path(sys.argv[1]).read_bytes()
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    for name, (t, v, s) in PRINTERS.items():
        p = out / f"doom-{name}.bbf"
        p.write_bytes(pack(image, t, v, s))
        print(f"{p}  (type {t}, version {v}, subversion {s})")


if __name__ == "__main__":
    main()
