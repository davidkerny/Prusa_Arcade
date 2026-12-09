#!/usr/bin/env python3
"""Data pack for prusa_duke3d: the user's DUKE3D.GRP -> what one firmware image carries.

The engine (next-hack's MGM240 port) reads the GRP as if it sat in external SPI flash at
0x40000000 (+4 bytes, then the GRP). The pack holds that image cut into 4 KB blocks, each
stored raw, as a raw deflate stream, or not at all (all 0x00 / all 0xFF). What is left out:
  - digitized sounds (VOC) and music (MID): the printer has a beeper only,
  - maps other than --maps (default E1L1): the 1919 KB of flash hold one level,
  - with --files LIST: every other GRP file except tiles, maps and palettes (the host
    test's file-use log); with --only-needed-files all of them (the firmware's pack),
  - with --budget BYTES: the pixels of the tiles that do not fit. The level's own tiles and
    the `must` lines of --tiers (tools/tiles.txt) are always in; then item after item of
    --tiers while the pack stays within the budget. A tile left out becomes 0xFF (the
    transparent colour): sizes and animations stay, so game logic is unchanged, and the
    pack's tile bitmap tells the engine (left-out rotations show the front view).
`raw` items of --tiers (and --raw-tiles) are stored raw whatever deflate would save: the
firmware gives the renderer their flash address (port/duke_port.c xb_tile_data), so they
cost no decompression. PALETTE.DAT is always raw: the engine uses its shade and
translucency tables (72 KB) in place instead of copying them into the flash cache.
A file left out is gone from the GRP directory too: the engine finds no such file.
Then (--add-cache) the "internal flash" image the ARM firmware recorded under qemu
(tools/make_data.py) is appended: next-hack's engine builds tables and level data in flash
at run time; here they come precomputed and the firmware only compares (port/duke_port.c).

  duke_pack.py DUKE3D.GRP out.pack [--maps E1L1] [--tiers tools/tiles.txt] [--budget BYTES]
               [--tiles used.txt] [--files used.txt | --only-needed-files] [--raw-tiles hot.txt]
  duke_pack.py --add-cache in.pack cache.bin out.pack

Without --budget every tile is in (the host test's pack).

Layout (little endian; port/duke_port.c reads it):
   0  "DN3DPAK3"
   8  u32 image size: the virtual flash image (4 bytes + the converted GRP), whole blocks
  12  u32 block count N
  16  u32 offset of the flash cache image in the pack (0 = none)
  20  u32 size of the flash cache image
  24  u32 end of the block data: no deflate stream reaches past it
  28  u32 offset of the tile bitmap (0 = every tile in): u32 tile count T, then T bits
      (bit 1 = the tile's pixels are in the pack), zero padding to 4 bytes
  32  N x u32 block entries: offset in the pack << 2 | kind
      kind 0: all 0x00, 1: raw 4 KB, 2: raw deflate stream, 3: all 0xFF
      then the tile bitmap, the raw blocks (in image order, so neighbours stay neighbours),
      the deflate streams, zero padding to 4 bytes, the flash cache image.
The output depends only on the inputs (fixed zlib settings): two builds give the same bytes.
"""
import argparse
import collections
import os
import struct
import sys
import zlib

from grp_report import anim_frames, map_tiles, read_art, read_grp

MAGIC = b"DN3DPAK3"
BLOCK = 4096
HDR = 32
# a block is stored deflated only if that saves at least this much (inflating costs time)
MIN_GAIN = 256
# never dropped by --files: the engine reads them through paths a short test run may miss
ALWAYS = {"PALETTE.DAT", "LOOKUP.DAT", "TABLES.DAT"}
RAW_FILES = {"PALETTE.DAT"}
MAX_RAM_FLAT = 8192  # engine/game/maincfg.h MAX_RAM_FLAT_SIZE: a bigger compressed flat is not drawn
# the panels of Duke's parallax skies (engine/game/premap.c setupbackdrop): offsets from the
# sky tile for the 8 directions; any other sky is one tile
SKIES = {80: (0, 2, 3, 0, 2, 0, 1, 0), 84: (0, 0, 4, 0, 0, 1, 2, 3), 89: (1, 2, 1, 3, 4, 0, 2, 3)}
TIERS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tiles.txt")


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


def read_list(path):
    """First column of every line that is not empty or a comment."""
    out = []
    for line in open(path):
        if line.strip() and not line.startswith("#"):
            out.append(line.split()[0])
    return out


def ranges(words):
    out = []
    for w in words:
        a, _, b = w.partition("-")
        out += range(int(a), int(b or a) + 1)
    return out


def read_tiers(path):
    """[(kind, comment, [tile or @name, ...])] in file order."""
    out = []
    for n, line in enumerate(open(path), 1):
        words = line.split("#")[0].split()
        if not words:
            continue
        kind, rest = words[0], words[1:]
        if kind not in ("must", "tiles", "raw") or not rest:
            sys.exit(f"{path}:{n}: expected must|tiles|raw and tile ranges")
        out.append((kind, (line.split("#", 1)[1].strip() if "#" in line else " ".join(rest)),
                    [w for w in rest if w.startswith("@")] + ranges(w for w in rest if not w.startswith("@"))))
    return out


def deflate(blk):
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9, zlib.Z_DEFAULT_STRATEGY)
    return c.compress(blk) + c.flush()


def block_kind(blk, raw):
    """(kind, stored bytes, deflate stream or None) of one image block."""
    if raw:
        return 1, BLOCK, None
    if blk.count(0) == BLOCK:
        return 0, 0, None
    if blk.count(0xFF) == BLOCK:
        return 3, 0, None
    z = deflate(blk)
    if len(z) + MIN_GAIN <= BLOCK:
        return 2, len(z), z
    return 1, BLOCK, None


def level_tiles(maps, tiles):
    """Tiles of the maps (with animation frames, sky panels); their flats and skies by use."""
    used, flats, sky = set(), collections.Counter(), collections.Counter()
    for blob in maps:
        used |= map_tiles(blob, tiles)[0]
        ns, = struct.unpack_from("<H", blob, 20)
        for i in range(ns):
            s = 22 + 40 * i
            cst, fst, cpic = struct.unpack_from("<hhh", blob, s + 12)
            fpic, = struct.unpack_from("<h", blob, s + 24)
            for st, pic in ((cst, cpic), (fst, fpic)):
                if st & 1:  # parallax
                    for k in SKIES.get(pic, (0,) * 8):
                        sky[pic + k] += 1
                else:
                    flats[pic] += 1
    used |= set(sky)
    return used, [p for p, _ in sorted(flats.items(), key=lambda kv: (-kv[1], kv[0]))], \
        [p for p, _ in sorted(sky.items(), key=lambda kv: (-kv[1], kv[0]))]


class Pack:
    """The image and what is kept/raw, with the exact pack size kept up to date."""

    def __init__(self, grp, spans, ntiles):
        image = struct.pack("<I", len(grp)) + grp
        self.nblocks = (len(image) + BLOCK - 1) // BLOCK
        self.full = image + bytes(self.nblocks * BLOCK - len(image))
        self.spans = spans  # tile -> (start, end) in the image
        self.img = bytearray(self.full)
        for s, e in spans.values():
            self.img[s:e] = b"\xff" * (e - s)
        self.kept, self.raw = set(), set()
        self.ntiles = ntiles
        self.cost = [block_kind(self.block(b), False)[1] for b in range(self.nblocks)]
        self.fixed = HDR + 4 * self.nblocks + 4 + (ntiles + 31) // 32 * 4 + 3

    def block(self, b, img=None):
        return bytes((img or self.img)[b * BLOCK:(b + 1) * BLOCK])

    def size(self):
        return self.fixed + sum(self.cost)

    def blocks_of(self, s, e):
        return range(s // BLOCK, (e - 1) // BLOCK + 1)

    def add(self, pics, raw_blocks=(), budget=None):
        """Keep pics (and store raw_blocks raw) if the pack stays within budget."""
        pics = [p for p in pics if p in self.spans and p not in self.kept]
        raw_blocks = set(raw_blocks) - self.raw
        touched = set(raw_blocks)
        for p in pics:
            touched.update(self.blocks_of(*self.spans[p]))
        if not touched:
            return True
        new = {}
        for b in touched:
            blk = bytearray(self.img[b * BLOCK:(b + 1) * BLOCK])
            for p in pics:
                s, e = self.spans[p]
                lo, hi = max(s, b * BLOCK), min(e, (b + 1) * BLOCK)
                if lo < hi:
                    blk[lo - b * BLOCK:hi - b * BLOCK] = self.full[lo:hi]
            new[b] = (bytes(blk), block_kind(bytes(blk), b in self.raw or b in raw_blocks)[1])
        if budget is not None and self.size() + sum(c - self.cost[b] for b, (_, c) in new.items()) > budget:
            return False
        for b, (blk, c) in new.items():
            self.img[b * BLOCK:(b + 1) * BLOCK] = blk
            self.cost[b] = c
        self.kept.update(pics)
        self.raw |= raw_blocks
        return True

    def add_raw(self, pics, budget=None):
        pics = [p for p in pics if p in self.spans]
        blocks = set()
        for p in pics:
            blocks.update(self.blocks_of(*self.spans[p]))
        return self.add(pics, blocks, budget)

    def write(self, path, all_tiles):
        kinds, streams = [], []
        for b in range(self.nblocks):
            k, _, z = block_kind(self.block(b), b in self.raw)
            kinds.append(k)
            if k == 2:
                streams.append((b, z))
        bitmap = b""
        if not all_tiles:
            bits = bytearray((self.ntiles + 7) // 8)
            for p in range(self.ntiles):
                if p in self.kept or p not in self.spans:
                    bits[p >> 3] |= 1 << (p & 7)
            bitmap = struct.pack("<I", self.ntiles) + bits
            bitmap += bytes(-len(bitmap) % 4)
        pos = HDR + 4 * self.nblocks
        bitmap_at = pos if bitmap else 0
        pos += len(bitmap)
        table, raw = list(kinds), bytearray()  # kinds 0 and 3: no data
        for b in range(self.nblocks):
            if kinds[b] == 1:
                table[b] = (pos + len(raw)) << 2 | 1
                raw += self.block(b)
        pos += len(raw)
        data = bytearray()
        for b, z in streams:
            table[b] = (pos + len(data)) << 2 | 2
            data += z
        end = pos + len(data)
        hdr = MAGIC + struct.pack("<IIIIII", len(self.full), self.nblocks, 0, 0, end, bitmap_at)
        pack = hdr + struct.pack("<%dI" % self.nblocks, *table) + bitmap + raw + data
        pack += bytes(-len(pack) % 4)
        open(path, "wb").write(pack)
        n = [kinds.count(k) for k in range(4)]
        print(f"pack {path}: GRP image {len(self.full) // 1024} KB in {self.nblocks} blocks "
              f"({n[1]} raw, {n[2]} deflated to {len(data) // 1024} KB, {n[0] + n[3]} empty) "
              f"-> {len(pack)} B")
        return len(pack)


def make_pack(a):
    files = read_grp(a.grp)
    maps = {m.strip().upper() + ".MAP" for m in a.maps.split(",") if m.strip()}
    used_files = None
    if a.files or a.only_needed_files:
        used_files = ({f.upper() for f in read_list(a.files)} if a.files else set()) | ALWAYS
    keep, gone = [], []
    for name, blob in files:
        u = name.upper()
        ext = u.rsplit(".", 1)[-1]
        drop = ext in ("VOC", "MID") or (ext == "MAP" and u not in maps)
        if used_files is not None and ext not in ("ART", "MAP") and u not in used_files:
            drop = True
        (gone if drop else keep).append((name, blob))
    print(f"files: {len(keep)} kept, {len(gone)} left out")

    grp = build_grp(keep)
    tiles, spans, file_span = {}, {}, {}
    off = 4 + 16 + 16 * len(keep)
    for name, blob in keep:
        file_span[name.upper()] = (off, off + len(blob))
        if name.upper().endswith(".ART"):
            read_art(blob, tiles)
            for pic, o, n in art_ranges(blob):
                if n:
                    spans[pic] = (off + o, off + o + n)
        off += len(blob)
    ntiles = max(tiles) + 1 if tiles else 0
    pk = Pack(grp, spans, ntiles)
    for f in RAW_FILES:
        if f in file_span:
            pk.add((), pk.blocks_of(*file_span[f]))

    if a.budget is None:  # everything: the host test
        pk.add(list(spans))
    else:
        level, flats, sky = level_tiles([b for n, b in keep if n.upper() in maps], tiles)
        def frames(pics):
            return [f for p in pics for f in sorted(anim_frames(tiles, p))]
        lines = [("must", "the level", sorted(level))] + read_tiers(a.tiers)
        if a.tiles:
            lines.append(("tiles", a.tiles, [int(t) for t in read_list(a.tiles)]))
        if a.raw_tiles:
            lines.append(("raw", a.raw_tiles, [int(t) for t in read_list(a.raw_tiles)]))
        size = lambda p: tiles[p][0] * tiles[p][1]
        named = {"@flats": flats, "@sky": sky, "@bigflats": [p for p in flats if size(p) > MAX_RAM_FLAT]}
        print(f"files and GRP directory: {pk.size()} B")
        for kind, what, pics in lines:
            items = []
            for p in pics:
                if isinstance(p, str):  # @name or @name:N (the first N)
                    name, _, n = p.partition(":")
                    if name not in named:
                        sys.exit(f"{a.tiers}: unknown {p}")
                    items += named[name][:int(n) if n else None]
                else:
                    items.append(p)
            before, n_in, left = pk.size(), 0, []
            for p in items:
                f = frames([p])
                if kind == "must":
                    pk.add(f)
                    ok = True
                else:
                    ok = pk.add_raw(f, a.budget) if kind == "raw" else pk.add(f, budget=a.budget)
                n_in += ok
                if not ok:
                    left.append(p)
            if kind == "must" and pk.size() > a.budget:
                sys.exit(f"the level and the must tiles need {pk.size()} B, budget {a.budget} B")
            print(f"  {kind:5} {what[:44]:44} {n_in:4}/{len(items):<4} +{pk.size() - before:7} B"
                  + (f"  left out: {' '.join(map(str, left[:12]))}{' ...' if len(left) > 12 else ''}" if left else ""))
        kept_px = sum(spans[p][1] - spans[p][0] for p in pk.kept)
        print(f"tiles: {len(pk.kept)} kept ({kept_px // 1024} KB of pixels), {len(spans) - len(pk.kept)} left out")
    return pk.write(a.out, a.budget is None)


def add_cache(inp, cache, out):
    pack = bytearray(open(inp, "rb").read())
    if pack[:8] != MAGIC:
        sys.exit("not a pack from tools/duke_pack.py")
    if struct.unpack_from("<I", pack, 16)[0]:
        sys.exit("pack has a flash cache already")
    cache = open(cache, "rb").read()
    pack += bytes(-len(pack) % 4)
    struct.pack_into("<II", pack, 16, len(pack), len(cache))
    pack += cache
    open(out, "wb").write(pack)
    print(f"pack {out}: + flash cache {len(cache) // 1024} KB -> {len(pack) // 1024} KB")


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--add-cache":
        if len(sys.argv) != 5:
            sys.exit(__doc__)
        return add_cache(*sys.argv[2:])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("grp")
    ap.add_argument("out")
    ap.add_argument("--maps", default="E1L1", help="comma separated, or ALL")
    ap.add_argument("--tiers", default=TIERS, help="tile priorities (default tools/tiles.txt)")
    ap.add_argument("--budget", type=int, help="pack size limit in bytes (without the flash cache)")
    ap.add_argument("--tiles", help="more tiles, after --tiers: one tile number per line")
    ap.add_argument("--files", help="file-use log: one GRP file name per line")
    ap.add_argument("--only-needed-files", action="store_true", help="tiles, maps and palettes only")
    ap.add_argument("--raw-tiles", help="tiles to store raw, after --tiers: one per line")
    a = ap.parse_args()
    if a.maps.upper() == "ALL":
        a.maps = ",".join(n[:-4] for n, _ in read_grp(a.grp) if n.upper().endswith(".MAP"))
    make_pack(a)


if __name__ == "__main__":
    main()
