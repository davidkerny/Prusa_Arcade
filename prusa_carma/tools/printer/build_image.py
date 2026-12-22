#!/usr/bin/env python3
"""The game's firmware image from the printer's ELF and a race snapshot (port/xb_plat.h).

  python3 tools/printer/build_image.py ELF SNAPSHOT OUT.bin

ELF: build/printer/carma.elf (make printer-elf). SNAPSHOT: the race loaded by that ELF's builder
half (tools/emu/run.py --snapshot-at-start), as it is or packed by tools/emu/pack_flash.py.
OUT.bin, for 0x08020200 (after the bootloader's part and the .bbf header), is

- the ELF's flash sections: vectors (the fault entries pointed at xb_log.c's screen), code,
  constants, the board's initial data;
- the static variables of the flash (.flashdata) and the race's flash data behind them, from the
  snapshot;
- the game's RAM of the snapshot in LZ4 blocks: static variables and loading's blocks (with the
  race heap's first header), the 3D window, the .ccm variables, the stack from the saved SP up;
- carma_image_hdr (port/xb_boot.c) filled in: where those are, their CRC-32, the registers.

Prints what takes the flash and the RAM; exit 1 when the image does not fit, when its code uses a
variable or constant that tools/emu/unused.py left out (a list older than the code: the linker map
beside the ELF tells), or when it holds the path of the folder it is built in or of the game's data.
"""
import json
import os
import re
import struct
import sys
import zlib

SRAM, SRAM_END = 0x20000100, 0x20030000
START_STACK = 4096  # port/xb_boot.c main() runs on the end of SRAM while it unpacks


def fail(msg):
    print("build_image: " + msg)
    sys.exit(1)


def lz4_block(src):
    """One LZ4 block (greedy with a hash chain, one step of laziness)."""
    n = len(src)
    out = bytearray()
    chains = {}
    anchor = i = 0

    def length(v):
        while v >= 255:
            out.append(255)
            v -= 255
        out.append(v)

    def find(at):
        best, dist = 0, 0
        if at > n - 12:
            return 0, 0
        for j in reversed(chains.get(src[at:at + 4], ())):
            if at - j > 65535:
                break
            if best and src[j + best] != src[at + best]:
                continue
            k = 4
            while at + k < n - 5 and src[j + k] == src[at + k]:
                k += 1
            if k > best:
                best, dist = k, at - j
                if k > 512:
                    break
        return best, dist

    def note(at):
        c = chains.setdefault(src[at:at + 4], [])
        c.append(at)
        if len(c) > 64:
            del c[:32]

    while i < n - 12:
        m, d = find(i)
        note(i)
        if m < 4:
            i += 1
            continue
        m2, d2 = find(i + 1)
        if m2 > m + 1:
            i += 1
            m, d = m2, d2
            note(i)
        lit = i - anchor
        out.append(min(lit, 15) << 4 | min(m - 4, 15))
        if lit >= 15:
            length(lit - 15)
        out += src[anchor:i]
        out += struct.pack("<H", d)
        if m - 4 >= 15:
            length(m - 4 - 15)
        for k in range(i + 1, min(i + m, n - 12), 1 if m < 64 else 7):
            note(k)
        i += m
        anchor = i
    lit = n - anchor
    out.append(min(lit, 15) << 4)
    if lit >= 15:
        length(lit - 15)
    out += src[anchor:]
    return bytes(out)


def lz4_unpack(src):
    out = bytearray()
    i = 0
    while i < len(src):
        token = src[i]
        i += 1
        n = token >> 4
        if n == 15:
            while True:
                n += src[i]
                i += 1
                if src[i - 1] != 255:
                    break
        out += src[i:i + n]
        i += n
        if i >= len(src):
            break
        off = src[i] | src[i + 1] << 8
        i += 2
        m = (token & 15) + 4
        if token & 15 == 15:
            while True:
                m += src[i]
                i += 1
                if src[i - 1] != 255:
                    break
        for _ in range(m):
            out.append(out[-off])
    return bytes(out)


class Elf:
    def __init__(self, path):
        d = self.data = open(path, "rb").read()
        phoff, shoff = struct.unpack_from("<II", d, 28)
        phsize, phnum, shsize, shnum = struct.unpack_from("<HHHH", d, 42)
        self.segments = []  # (load address, bytes)
        for i in range(phnum):
            t, off, _, paddr, filesz = struct.unpack_from("<IIIII", d, phoff + i * phsize)
            if t == 1 and filesz:
                self.segments.append((paddr, d[off:off + filesz]))
        heads = [struct.unpack_from("<IIIIIIIIII", d, shoff + i * shsize) for i in range(shnum)]
        self.symbols = {}
        self.sections = {}
        names = heads[struct.unpack_from("<H", d, 50)[0]]
        for h in heads:
            name = d[names[4] + h[0]:d.index(b"\0", names[4] + h[0])].decode()
            self.sections[name] = (h[3], h[5])
            if h[1] != 2:
                continue
            strtab = heads[h[6]][4]
            for k in range(h[4], h[4] + h[5], 16):
                n, value, size, info, _, shndx = struct.unpack_from("<IIIBBH", d, k)
                if n and shndx:
                    s = d[strtab + n:d.index(b"\0", strtab + n)].decode()
                    if s not in self.symbols or info >> 4 == 1:
                        self.symbols[s] = value


def check_left_out(map_path):
    """No function of the race names data that is not in the image. (The functions the snapshot is taken
    in, DoGame and its callers, do: what they use of it is behind them.)"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "emu"))
    import linkgraph
    graph = linkgraph.Graph(map_path)
    before = re.compile(r"\.text\.(DoGame|DoProgram|GameMain|original_main|main|carma_builder\w*)$")
    bad = []
    for u in graph.units:
        if u.out == ".text" and not before.match(u.name):
            # port/xb_*.c choose between the builder's data and the printer's as they run
            gone = (".loaderdata",) if re.search(r"(^|/)port/", u.obj) else (".loaderdata", ".emu_data")
            bad += ["%s uses %s" % (u.name, t.name) for t in graph.refs(u) if t.out in gone]
    if bad:
        fail("left out of the image, but its code uses it (run make snapshot-check again):\n  " + "\n  ".join(bad))


class Snapshot:
    def __init__(self, path):
        with open(path, "rb") as f:
            (n,) = struct.unpack("<I", f.read(4))
            self.head = json.loads(f.read(n))
            self.regions = []
            while True:
                h = f.read(8)
                if len(h) < 8:
                    break
                base, size = struct.unpack("<II", h)
                self.regions.append((base, zlib.decompress(f.read(size))))

    def read(self, lo, hi):
        for base, data in self.regions:
            if base <= lo and hi <= base + len(data):
                return data[lo - base:hi - base]
        fail("the snapshot does not hold 0x%08x-0x%08x" % (lo, hi))

    def word(self, a):
        return struct.unpack("<I", self.read(a, a + 4))[0]


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    elf, snap = Elf(sys.argv[1]), Snapshot(sys.argv[2])
    sym = elf.symbols
    start, limit = sym["g_vectors"], sym["__flash_end"]
    data_start, arena = sym["__flashdata_start__"], sym["__fd_arena_start"]
    core, fpu = snap.head["core"], snap.head["fpu"]
    if snap.head.get("elf") != zlib.crc32(elf.data):
        fail("the snapshot comes from another build of the ELF")
    check_left_out(os.path.splitext(sys.argv[1])[0] + ".map")

    image = bytearray(b"\xff" * (arena - start))
    for a, d in elf.segments:
        lo, hi = max(a, start), min(a + len(d), arena)
        if lo < hi:
            image[lo - start:hi - start] = d[lo - a:hi - a]

    def put(a, words):
        struct.pack_into("<%dI" % len(words), image, a - start, *words)

    # a damaged race stops at a screen with the registers (xb_log.c), not at board.c's plain one
    put(start + 3 * 4, [sym["xb_fault"] | 1] * 4)
    # DMA2 stream 5 is done: port/xb_game_io.c sends the picture's next piece (it calls lcd.c's
    # handler, which the vector pointed at)
    vector = (16 + 68) * 4
    if struct.unpack_from("<I", image, vector)[0] & ~1 != sym["DMA2_Stream5_IRQHandler"] & ~1:
        fail("the display's DMA interrupt is not where it should be")
    put(start + vector, [sym["xgio_dma_irq"] | 1])

    # the flash data: .flashdata as the loader left it, then the race's blocks
    flash_end = snap.head.get("flash_end") or snap.word(sym["fd_next"])
    image[data_start - start:] = snap.read(data_start, (flash_end + 7) & ~7)

    def same_everywhere(data):
        for folder in (os.getcwd(), snap.head["semihost"].get("game")):
            if folder and folder.encode() in data:
                fail("%s is in the image: another folder would give another firmware (tools/emu/run.py)" % folder)

    same_everywhere(image)

    # the game's RAM
    ram_lo, ram_hi = sym["__game_ram_start__"], snap.word(sym["race_base"]) + 8
    sp, stack_top = core["SP"], sym["__stack_top"]
    if ram_hi > SRAM_END - START_STACK:
        fail("no room for the start's stack above the game's RAM")
    ram = [(ram_lo, ram_hi), (0x10000000, sym["_eccm"]), (sp, stack_top)]
    screen = [(sym["carma_window_colour"], 192 * 120, b"\0"), (sym["carma_window_depth"], 192 * 120 * 2, b"\xff")]
    packed = bytearray()
    raw_total = 0
    regions = 0
    for lo, hi in ram:
        if hi <= lo:
            continue
        raw = bytearray(snap.read(lo, hi))
        for a, n, fill in screen:  # the race draws them: black and far
            if lo <= a and a + n <= hi:
                raw[a - lo:a - lo + n] = fill * n
        raw = bytes(raw)
        same_everywhere(raw)
        blob = lz4_block(raw)
        if lz4_unpack(blob) != raw:
            fail("LZ4: 0x%08x does not come back" % lo)
        blob_padded = blob + bytes(-len(blob) & 3)
        packed += struct.pack("<III", lo, len(raw), len(blob)) + blob_padded
        raw_total += len(raw)
        regions += 1
    packed_at = start + len(image)
    image += packed
    image_end = start + len(image)

    put(sym["carma_image_hdr"], [0x474D4943, packed_at, len(packed), zlib.crc32(bytes(packed)), regions]
        + [core["R%d" % i] for i in range(4, 12)] + [sp, core["LR"], core["PC"]]
        + [w for i in range(8, 16) for w in (fpu["D%d" % i] & 0xFFFFFFFF, fpu["D%d" % i] >> 32)]
        + [core["FPSCR"], image_end])

    with open(sys.argv[3], "wb") as f:
        f.write(image)

    def size(name):
        return elf.sections.get(name, (0, 0))[1]

    print("image %s: %d B of %d (%d free)" % (os.path.basename(sys.argv[3]), len(image), limit - start,
                                              limit - image_end))
    for name, n in (("code (.text)", size(".text")), ("constants (.rodata)", size(".rodata")),
                    ("static variables in flash (.flashdata)", arena - data_start),
                    ("the race's flash data", flash_end - arena),
                    ("the race's RAM, %d B packed" % raw_total, len(packed))):
        print("  %8d  %s" % (n, name))
    print("RAM: the board %d B, the game's static variables %d B, the 3D window %d B, loading's blocks %d B, "
          "free for the race %d B" % (sym["_ebss"] - SRAM, sym["__game_ram_end__"] - ram_lo,
                                      sym["__heap_start"] - sym["__game_ram_end__"],
                                      ram_hi - 8 - sym["__heap_start"], SRAM_END - ram_hi))
    print("CCM: depth buffer and variables %d B, the stack %d B of %d in use at the snapshot" % (
        sym["_eccm"] - 0x10000000, stack_top - sp, stack_top - sym["_eccm"]))
    if image_end > limit:
        fail("%d B too much for the printer's flash" % (image_end - limit))
    return 0


if __name__ == "__main__":
    sys.exit(main())
