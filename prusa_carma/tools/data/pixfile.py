#!/usr/bin/env python3
"""BRender binary pixelmap files (.PIX): read, list, write.

A file is a sequence of chunks: id (u32 BE), length (u32 BE), data. FID_FILE_INFO (18) first,
then per pixelmap FID_OLD_PIXELMAP (3, the game's files: type u8, row_bytes, width, height,
origin_x, origin_y u16 BE, identifier asciz) or FID_PIXELMAP (61: the same with mip_offset u16
before the identifier), FID_PIXELS (33: count u32 BE, element size u32 BE, the pixels), maybe
FID_ADD_MAP (34), and FID_END (0) after each. Unknown chunks are kept as they
are (engine/brender/core/pixelmap/pmfile.c, core/fw/datafile.c).

  python3 -I tools/data/pixfile.py FILE.PIX...      lists the pixelmaps
"""
import struct
import sys

FID_END, FID_OLD_PIXELMAP, FID_FILE_INFO, FID_PIXELS, FID_ADD_MAP, FID_PIXELMAP = 0, 3, 18, 33, 34, 61


class Pixelmap:
    def __init__(self, ptype, row_bytes, width, height, ox, oy, mip, name, old=False):
        self.old = old          # FID_OLD_PIXELMAP (no mip_offset)
        self.type, self.row_bytes, self.width, self.height = ptype, row_bytes, width, height
        self.origin = (ox, oy)
        self.mip = mip
        self.name = name
        self.pixels = None      # bytes, row_bytes * height (8-bit types)
        self.elem = 1           # element size of the pixels chunk


def read_chunks(data):
    pos = 0
    while pos + 8 <= len(data):
        cid, length = struct.unpack_from(">II", data, pos)
        yield cid, data[pos + 8:pos + 8 + length]
        pos += 8 + length


def parse(data):
    """[(kind, payload)]: kind 'pm' with a Pixelmap, or 'raw' with (cid, bytes)."""
    items = []
    cur = None
    for cid, body in read_chunks(data):
        if cid == FID_PIXELMAP:
            ptype, rb, w, h, ox, oy, mip = struct.unpack_from(">BHHHHHH", body, 0)
            name = body[13:body.index(b"\0", 13)].decode("latin-1")
            cur = Pixelmap(ptype, rb, w, h, ox, oy, mip, name)
            items.append(("pm", cur))
        elif cid == FID_OLD_PIXELMAP:
            ptype, rb, w, h, ox, oy = struct.unpack_from(">BHHHHH", body, 0)
            name = body[11:body.index(b"\0", 11)].decode("latin-1")
            cur = Pixelmap(ptype, rb, w, h, ox, oy, 0, name, old=True)
            items.append(("pm", cur))
        elif cid == FID_PIXELS and cur is not None:
            count, elem = struct.unpack_from(">II", body, 0)
            cur.elem = elem
            cur.pixels = body[8:8 + count * elem]
        else:
            items.append(("raw", (cid, body)))
    return items


def pixelmap_chunks(pm):
    name = pm.name.encode("latin-1") + b"\0"
    if pm.old:
        head = struct.pack(">BHHHHH", pm.type, pm.row_bytes, pm.width, pm.height, pm.origin[0],
                           pm.origin[1]) + name
        out = struct.pack(">II", FID_OLD_PIXELMAP, len(head)) + head
    else:
        head = struct.pack(">BHHHHHH", pm.type, pm.row_bytes, pm.width, pm.height, pm.origin[0],
                           pm.origin[1], pm.mip) + name
        out = struct.pack(">II", FID_PIXELMAP, len(head)) + head
    if pm.pixels is not None:
        body = struct.pack(">II", len(pm.pixels) // pm.elem, pm.elem) + pm.pixels
        out += struct.pack(">II", FID_PIXELS, len(body)) + body
    return out


def write(items):
    out = b""
    for kind, payload in items:
        if kind == "pm":
            out += pixelmap_chunks(payload)
        else:
            cid, body = payload
            out += struct.pack(">II", cid, len(body)) + body
    return out


def main():
    for path in sys.argv[1:]:
        with open(path, "rb") as f:
            items = parse(f.read())
        for kind, pm in items:
            if kind == "pm":
                print("%s %-14s type %2d %4dx%-4d row %4d origin %s mip %d pixels %s" % (
                    path, pm.name, pm.type, pm.width, pm.height, pm.row_bytes, pm.origin, pm.mip,
                    len(pm.pixels) if pm.pixels is not None else None))
    return 0


if __name__ == "__main__":
    sys.exit(main())
