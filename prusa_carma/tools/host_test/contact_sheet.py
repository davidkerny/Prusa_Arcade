#!/usr/bin/env python3
"""The PC test's screenshots (PPM, the game's back buffer: 320x200 or 640x480) -> PNG files,
and a contact sheet of all of them, 5 per row, each labelled with its name.
(From prusa_quake; cells take the size of the first shot.)

  python3 tools/host_test/contact_sheet.py build/host/boot build/host/boot-sheet.png

Needs Pillow for the contact sheet; without it only the PNG files are written.
"""
import struct
import sys
import zlib
from pathlib import Path


def read_ppm(path):
    data = path.read_bytes()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    return w, h, parts[3][:w * h * 3]


def write_png(path, w, h, pix):
    rows = b"".join(b"\0" + pix[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def main():
    shots = Path(sys.argv[1])
    files = sorted(shots.glob("*.ppm"))
    for f in files:
        w, h, pix = read_ppm(f)
        write_png(f.with_suffix(".png"), w, h, pix)
    if len(sys.argv) < 3 or not files:
        return
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("contact sheet: no Pillow, skipped")
        return
    cols, label = 5, 18
    w, h, _ = read_ppm(files[0])
    rows = (len(files) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * w, rows * (h + label)), (24, 24, 24))
    draw = ImageDraw.Draw(sheet)
    for i, f in enumerate(files):
        im = Image.open(f.with_suffix(".png"))
        x, y = (i % cols) * w, (i // cols) * (h + label)
        sheet.paste(im, (x, y + label))
        draw.text((x + 4, y + 3), f.stem, fill=(230, 230, 230))
    sheet.save(sys.argv[2])
    print(f"contact sheet: {sys.argv[2]} ({len(files)} screenshots, {sheet.width}x{sheet.height})")


if __name__ == "__main__":
    main()
