#!/usr/bin/env python3
"""Convert the host test's PPM screenshots to PNG (240x160 ones 2x, like the 480x320 display)."""
import struct
import sys
import zlib
from pathlib import Path


def ppm_to_png(src, dst, scale=None):
    data = Path(src).read_bytes()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    scale = scale or (2 if w <= 240 else 1)  # the hi-res build's are the display's 480x320
    pix = parts[3]
    rows = []
    for y in range(h):
        row = pix[y * w * 3:(y + 1) * w * 3]
        wide = b"".join(row[x * 3:x * 3 + 3] * scale for x in range(w))
        rows += [b"\0" + wide] * scale

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
    Path(dst).write_bytes(png)


for d in sys.argv[1:]:
    for f in sorted(Path(d).glob("*.ppm")):
        ppm_to_png(f, f.with_suffix(".png"))
        f.unlink()
