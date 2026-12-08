#!/usr/bin/env python3
"""Data pack for prusa_duke3d: the user's DUKE3D.GRP -> what one firmware image carries.

The engine (next-hack's MGM240 port) reads the GRP as if it sat in external SPI flash at
0x40000000 (+4 bytes, then the GRP). The pack holds that image cut into 4 KB blocks; blocks
that are all zero cost nothing. What is left out:
  - digitized sounds (VOC): the printer has a beeper only,
  - maps other than --maps (default E1L1): the 1919 KB of flash hold one level,
  - with --tiles LIST: the pixels of every tile not in LIST (a tile-use log of the host test
    plus what the maps reference); tile sizes and animations stay, so game logic is unchanged.
Then (--cache) the "internal flash" image tools/cachegen recorded is appended: next-hack's
engine builds tables and level data in flash at run time; here they come precomputed and the
firmware only compares (port/duke_port.c).

  duke_pack.py DUKE3D.GRP out.pack [--maps E1L1] [--tiles used.txt] [--music on|off]
  duke_pack.py --add-cache in.pack cache.bin zones.txt out.pack

Layout: see port/duke_port.c.
"""
import argparse
import struct
import sys

from grp_report import anim_frames, map_tiles, read_art, read_grp

MAGIC = b"DN3DPAK1"
BLOCK = 4096
ZONES = 8
HDR = 24 + 4 * ZONES


def art_ranges(blob):
    """(tile number, offset, size) of every tile's pixels in an ART file."""
    _, _, start, end = struct.unpack_from("<4i", blob, 0)
    cnt = end - start + 1
    sx = struct.unpack_from("<%dh" % cnt, blob, 16)
    sy = struct.unpack_from("<%dh" % cnt, blob, 16 + 2 * cnt)
    off = 16 + 8 * cnt
    for i in range(cnt):
        n = max(sx[i], 0) * max(sy[i], 0)
        yield start + i, off, n
        off += n


def build_grp(files):
    out = bytearray(b"KenSilverman" + struct.pack("<I", len(files)))
    for name, blob in files:
        out += name.encode("ascii").ljust(12, b"\0") + struct.pack("<I", len(blob))
    for _, blob in files:
        out += blob
    return bytes(out)


def make_pack(a):
    files = read_grp(a.grp)
    maps = {m.strip().upper() + ".MAP" for m in a.maps.split(",") if m.strip()}
    keep = []
    for name, blob in files:
        ext = name.rsplit(".", 1)[-1].upper()
        if ext == "VOC" or (ext == "MAP" and name.upper() not in maps) or (ext == "MID" and a.music == "off"):
            continue
        keep.append((name, blob))
    if a.tiles:
        tiles = {}
        for name, blob in keep:
            if name.upper().endswith(".ART"):
                read_art(blob, tiles)
        used = set()
        for line in open(a.tiles):
            if line.strip() and not line.startswith("#"):
                used |= anim_frames(tiles, int(line.split()[0]))
        for name, blob in keep:
            if name.upper().endswith(".MAP"):
                used |= map_tiles(blob, tiles)[0]
        out, dropped = [], 0
        for name, blob in keep:
            if name.upper().endswith(".ART"):
                b = bytearray(blob)
                for pic, off, n in art_ranges(blob):
                    if pic not in used and n:
                        b[off:off + n] = bytes(n)
                        dropped += n
                blob = bytes(b)
            out.append((name, blob))
        keep = out
        print(f"tiles: {len(used)} kept, {dropped // 1024} KB of pixels left out")
    grp = build_grp(keep)
    image = struct.pack("<I", len(grp)) + grp
    nblocks = (len(image) + BLOCK - 1) // BLOCK
    image += bytes(nblocks * BLOCK - len(image))
    table, payload = [], bytearray()
    data_start = HDR + 4 * nblocks
    for b in range(nblocks):
        blk = image[b * BLOCK:(b + 1) * BLOCK]
        if not any(blk):
            table.append(0)
        else:
            table.append((data_start + len(payload)) << 2 | 1)
            payload += blk
    hdr = MAGIC + struct.pack("<III", len(image), nblocks, 0) + struct.pack("<I", 0) + bytes(4 * ZONES)
    pack = hdr + struct.pack("<%dI" % nblocks, *table) + payload
    open(a.out, "wb").write(pack)
    print(f"pack {a.out}: GRP image {len(image) // 1024} KB in {nblocks} blocks, "
          f"{len(payload) // BLOCK} stored -> {len(pack) // 1024} KB")


def add_cache(inp, cache, zones, out):
    pack = bytearray(open(inp, "rb").read())
    if pack[:8] != MAGIC:
        sys.exit("not a pack")
    cache = open(cache, "rb").read()
    z = [int(x, 0) for x in open(zones).read().split()]
    if len(z) != ZONES:
        sys.exit("zones file: expected %d numbers" % ZONES)
    pack += bytes(-len(pack) % 4)
    struct.pack_into("<II", pack, 16, len(pack), len(cache))
    struct.pack_into("<%dI" % ZONES, pack, 24, *z)
    pack += cache
    open(out, "wb").write(pack)
    print(f"pack {out}: + flash cache {len(cache) // 1024} KB -> {len(pack) // 1024} KB")


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--add-cache":
        if len(sys.argv) != 6:
            sys.exit(__doc__)
        return add_cache(*sys.argv[2:])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("grp")
    ap.add_argument("out")
    ap.add_argument("--maps", default="E1L1", help="comma separated, or ALL")
    ap.add_argument("--tiles", help="tile-use log: one tile number per line")
    ap.add_argument("--music", default="on", choices=["on", "off"])
    a = ap.parse_args()
    if a.maps.upper() == "ALL":
        a.maps = ",".join(n[:-4] for n, _ in read_grp(a.grp) if n.upper().endswith(".MAP"))
    make_pack(a)


if __name__ == "__main__":
    main()
