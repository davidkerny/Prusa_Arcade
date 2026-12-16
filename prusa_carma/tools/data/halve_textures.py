#!/usr/bin/env python3
"""A copy of the game data with the material textures at half size (phase C: flash budget).

  python3 -I tools/data/halve_textures.py SRC DST [--min N]

SRC and DST are folders holding DATA/ (SRC e.g. build/data/carmdemo from make demo-data).
DST gets hard links to every file of SRC but the .PIX files in DATA/PIXELMAP, which are
rewritten: each pixelmap that a material uses as its colour map (an FID_COLOUR_MAP_REF name in
DATA/MATERIAL/*.MAT) and whose width and height are powers of two, at least 2*N (default N =
32), becomes half as wide and half as high, keeping the top-left pixel of each 2x2 block (the
8-bit palette and its shade ramps stay valid: no averaging across colours). UVs need no change:
BRender scales them by the texture size at draw time. Other pixelmaps (pedestrian and gib
sprites, which the game sizes by their pixels, fonts, the HUD) stay as they are.
"""
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pixfile  # noqa: E402

REF = re.compile(rb"\x00\x00\x00\x1c....([\x21-\x7e]+)\x00", re.S)  # FID_COLOUR_MAP_REF


def pow2(n):
    return n > 0 and n & (n - 1) == 0


def colour_maps(data_dir):
    names = set()
    mat_dir = os.path.join(data_dir, "MATERIAL")
    for f in sorted(os.listdir(mat_dir)):
        if f.upper().endswith(".MAT"):
            with open(os.path.join(mat_dir, f), "rb") as h:
                for m in REF.finditer(h.read()):
                    names.add(m.group(1).decode("latin-1").upper())
    return names


def halve(pm):
    w, h = pm.width // 2, pm.height // 2
    src = pm.pixels
    rows = []
    for y in range(h):
        row = src[(2 * y) * pm.row_bytes:(2 * y) * pm.row_bytes + pm.width]
        rows.append(row[0::2])
    pm.pixels = b"".join(rows)
    pm.width, pm.height, pm.row_bytes = w, h, w
    pm.origin = (pm.origin[0] // 2, pm.origin[1] // 2)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    minimum = 32
    if "--min" in sys.argv:
        minimum = int(sys.argv[sys.argv.index("--min") + 1])
        args = [a for a in args if a != str(minimum)]
    if len(args) != 2:
        print(__doc__)
        return 2
    src, dst = args
    src_data = os.path.join(src, "DATA")
    if not os.path.isdir(src_data):
        print("%s has no DATA/" % src)
        return 1
    if os.path.exists(dst):
        shutil.rmtree(dst)
    shutil.copytree(src, dst, copy_function=os.link)
    maps = colour_maps(src_data)
    pix_dir = os.path.join(dst, "DATA", "PIXELMAP")
    before = after = count = 0
    for f in sorted(os.listdir(pix_dir)):
        if not f.upper().endswith(".PIX"):
            continue
        path = os.path.join(pix_dir, f)
        with open(path, "rb") as h:
            data = h.read()
        items = pixfile.parse(data)
        changed = False
        for kind, pm in items:
            if (kind == "pm" and pm.name.upper() in maps and pm.type == 3 and pm.pixels is not None
                    and pow2(pm.width) and pow2(pm.height) and pm.width >= 2 * minimum
                    and pm.height >= 2 * minimum and pm.row_bytes == pm.width):
                before += len(pm.pixels)
                halve(pm)
                after += len(pm.pixels)
                count += 1
                changed = True
        if changed:
            out = pixfile.write(items)
            os.unlink(path)  # a hard link to SRC: replace, do not write through
            with open(path, "wb") as h:
                h.write(out)
    print("%s: %d textures halved, %d -> %d bytes of pixels (%d colour maps in the materials)"
          % (dst, count, before, after, len(maps)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
