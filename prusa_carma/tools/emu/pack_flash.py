#!/usr/bin/env python3
"""Pack a race snapshot's flash data (HANDOFF.md, phase C: the printer's image).

  python3 tools/emu/pack_flash.py ELF PROFILE PC.LOG A.SNAP B.SNAP OUT.SNAP [--list FILE]
      [--unused FILE] [--code SECTION,...] [--no-merge] [--keep-dead]

A.SNAP and B.SNAP: the same race loaded twice by the snapshot builder ELF (tools/emu/run.py
--snapshot-at-start), B with the arenas starting a little later (--arena-shift 65536
--stop-at-snapshot). Everything else is the same in both, so the words that differ by exactly
that shift are the pointers into the arenas, all of them and nothing else; any other difference
stops the tool. PROFILE: where each allocation went (tools/emu/make_profile.py). PC.LOG: the
PC test's run with --alloc-log that the profile was made of (the blocks' classes and files).

With exact pointers the flash data can be laid out again as a linker would. OUT.SNAP is A with:

- blocks nothing in the race can reach left out: the walk starts at the static variables the
  image's code refers to (the compiler's relocations, tools/emu/linkgraph.py), the live stack,
  the registers and the RAM heap, and follows pointers through static variables and blocks.
  BRender's registry (out of the image) and its resource lists (below) do not count: they only
  serve loading and freeing;
- the resource headers off (24 bytes before each BrResAllocate block: list links, class, size,
  a check value; core/fw/resource.c) with the padding that aligned the data after them: only
  freeing, adding and removing resources read them, which for a block in flash is loading's (the
  printer's ELF has none, CARMA_RES_APART: only the padding goes, found through its table);
- blocks with equal contents (pointers compared by what they point to) kept once, in the
  classes whose addresses the game does not compare (MERGE below);
- the rest one after the other at 4-byte alignment.

Every pointer in the RAM, the static variables, the stack, the registers and the blocks is
rewritten. One to something left out (only static variables no code uses and the list links of
blocks in RAM hold any) becomes an address in the emulator-only arena, so that using it is a
miss (run.py --restore OUT.SNAP --protect), as it is a fault on the printer. The race must play
on exactly as from A.SNAP: the same screenshots. OUT.SNAP's JSON header has two entries more:
"flash_data" [start, end] and "flash_end", the end of the packed flash data (the first address
after it, a multiple of 4; tools/printer/build_image.py).

ELF may be make emu's or the printer's (make printer-elf). The arena of temporary blocks is left as
it is, and so are, but for pointers into the flash data, the variables and the heap of the
printer's ELF's builder (.emu_data): the printer has neither.

Prints the flash data's size by class before and after. --list FILE: one line per block (what
became of it and through what the race reaches it). --unused FILE: the static variables and
constants nothing in the race reaches, for tools/emu/unused.py: "emu" (the snapshot builder's
platform uses it) or "loader", output section, size, input section, object. --code: more output sections whose code runs
after a restore and must find what it reads (.emu_text: the snapshot builder's platform in the
printer's ELF, for a restored run whose platform reads what no race does). --no-merge,
--keep-dead: without that step (to look for a culprit).
"""
import bisect
import collections
import hashlib
import json
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from linkgraph import Graph, Object  # noqa: E402

TEMP_END = 0x34000000  # the emulator-only arena's end (tools/emu/run.py)
GONE = TEMP_END - 0x1000  # what pointers to blocks left out become
RES_HEADER, RES_MAGIC = 24, 0xDEADBEEF
EMUDATA = 0x34000000  # the variables and the heap of the printer's ELF's builder
CODE = {".text", ".loadertext", ".emu_text", ".emu_libtext", ".isr_vector", ".init", ".fini"}
NOT_ON_PRINTER = CODE | {".emu_data", ".loaderdata"}  # and the code itself, which is not followed
# Classes whose equal blocks are kept once: contents only, nobody asks which of two it is. Not
# actors, materials, models and pixelmap headers: the game compares their addresses.
MERGE = {
    "BR_MEMORY_PIXELS", "BR_MEMORY_STRING", "BR_MEMORY_OBJECT", "BR_MEMORY_OBJECT_DATA",
    "BR_MEMORY_PREPARED_MODEL", "BR_MEMORY_BOUNDS", "BR_MEMORY_VERTICES", "BR_MEMORY_FACES",
    "kMem_ped_sequences", "kMem_ped_action_list", "kMem_ped_instructions", "kMem_columns_x",
    "kMem_columns_z", "kMem_damage_clauses", "kMem_powerup_int_parms", "kMem_powerup_float_parms",
    "kMem_misc_string", "kMem_oppo_text_str", "kMem_oppo_text_chunk", "kMem_shade_table_copy",
}


def fail(msg):
    print("pack_flash: " + msg)
    sys.exit(1)


class Snapshot:
    """The registers and the memory regions of a snapshot (tools/emu/run.py)."""

    def __init__(self, path):
        self.regions = {}
        with open(path, "rb") as f:
            (n,) = struct.unpack("<I", f.read(4))
            self.head = json.loads(f.read(n))
            while True:
                h = f.read(8)
                if len(h) < 8:
                    break
                base, length = struct.unpack("<II", h)
                self.regions[base] = bytearray(zlib.decompress(f.read(length)))

    def save(self, path):
        with open(path, "wb") as f:
            h = json.dumps(self.head).encode()
            f.write(struct.pack("<I", len(h)) + h)
            for base, data in self.regions.items():
                blob = zlib.compress(bytes(data), 1)
                f.write(struct.pack("<II", base, len(blob)) + blob)

    def region(self, a):
        for base, data in self.regions.items():
            if base <= a < base + len(data):
                return base, data
        return None, None

    def word(self, a):
        base, data = self.region(a)
        return struct.unpack_from("<I", data, a - base)[0]

    def put(self, a, v):
        base, data = self.region(a)
        struct.pack_into("<I", data, a - base, v)


def differing_words(a, b):
    """(offset, word in a, word in b) of the words that differ."""
    if len(b) < len(a):
        b = bytes(b) + bytes(len(a) - len(b))
    for p in range(0, len(a) & ~3, 4096):
        pa, pb = a[p:p + 4096], b[p:p + 4096]
        if pa != pb:
            n = len(pa) // 4
            wa, wb = struct.unpack("<%dI" % n, pa[:4 * n]), struct.unpack("<%dI" % n, pb[:4 * n])
            for i in range(n):
                if wa[i] != wb[i]:
                    yield p + 4 * i, wa[i], wb[i]


class Strings:
    """The string constants' input sections: the linker merges them, the map does not say what
    went where, so a pointer in memory to a string means every section that holds its text."""

    def __init__(self, graph, elf):
        with open(elf, "rb") as f:
            self.image = Object(f.read())
        self.lots = []  # (text, unit)
        for u in graph.all:
            if ".str1." in u.name and u.size:
                o = graph.objects[u.obj]
                for i, name in enumerate(o.names):
                    if name == u.name and graph.unit_of_section(u.obj, i) is u:
                        self.lots.append((o.data[o.sections[i][4]:o.sections[i][4] + o.sections[i][5]], u))
        self.found = {}

    def holding(self, a):
        if a not in self.found:
            text = b""
            for s in self.image.sections:
                if s[1] == 1 and s[3] <= a < s[3] + s[5]:
                    at = s[4] + a - s[3]
                    text = self.image.data[at:self.image.data.index(b"\0", at) + 1]
            self.found[a] = [u for lot, u in self.lots if text and self.has(lot, text, int(u.name[-1]))]
        return self.found[a]

    @staticmethod
    def has(lot, text, step):
        """Is text a string of the section, not only the end or the padding of one?"""
        at = lot.find(text)
        while at >= 0:
            if at % step == 0 and (at == 0 or lot[at - 1] == 0):
                return True
            at = lot.find(text, at + 1)
        return False


def main():
    args = sys.argv[1:]
    opts = {}
    for o in ("--list", "--unused", "--code"):
        if o in args:
            i = args.index(o)
            opts[o] = args[i + 1]
            del args[i:i + 2]
    for o in ("--no-merge", "--keep-dead"):
        if o in args:
            opts[o] = True
            args.remove(o)
    if len(args) != 6:
        print(__doc__)
        return 2
    elf, profile, log, snap_a, snap_b, out_path = args
    with open(profile, "rb") as f:
        prof = f.read()
    snap, other = Snapshot(snap_a), Snapshot(snap_b)
    sizes, arenas = snap.head["allocs"], snap.head["arenas"]
    if len(sizes) != len(prof):
        fail("%s has %d allocations, %s %d" % (snap_a, len(sizes), profile, len(prof)))
    printer = "fd_next" in arenas
    align = 4 if printer else 8
    flash0 = (arenas["fd_next" if printer else "ro_next"] + align - 1) & -align
    temp0 = arenas["temp_next"]
    shift = other.head["arena_shift"]
    graph = Graph(os.path.splitext(elf)[0] + ".map")
    code = {".text", ".isr_vector"} | set(filter(None, opts.get("--code", "").split(",")))
    outside = NOT_ON_PRINTER - ({".emu_data"} if ".emu_text" in code else set())  # not followed

    # the blocks of the flash data at the addresses the allocator gave them: one after another
    # (port/xb_heap.c at 4-byte, port/mem_track.c at 8-byte alignment)
    cls, src = {}, {}
    cur = "-"
    with open(log, errors="replace") as f:
        for line in f:
            p = line.split()
            if len(p) == 3 and p[0] == "file":
                cur = p[2]
            elif len(p) == 4 and p[0] == "alloc" and int(p[1]) <= len(prof):
                cls[int(p[1])], src[int(p[1])] = p[2], cur
    blocks, seqs = [], []  # (address, size), allocation number
    pos = flash0
    for q in range(1, len(prof) + 1):
        if prof[q - 1] == ord("O"):
            pos = (pos + align - 1) & -align
            blocks.append((pos, sizes[q - 1]))
            seqs.append(q)
            pos += sizes[q - 1]
    flash1 = pos
    starts = [a for a, z in blocks]

    def block_at(v):
        i = bisect.bisect_right(starts, v) - 1
        return i if i >= 0 and v < blocks[i][0] + max(blocks[i][1], 1) else None

    # the pointers into the flash data: address -> value
    stack_low, stack_top = snap.head["stack"]
    sp = snap.head["core"]["SP"]
    pointers = {}
    for base, data in snap.regions.items():
        if base == temp0:
            continue
        b = other.regions[base]
        if base <= flash0 < base + len(data):  # the arena's words are `shift` later in the other
            k = flash0 - base
            b = b[:k] + b[k + shift:]
        for off, va, vb in differing_words(data, b):
            a = base + off
            if stack_low <= a < sp:
                continue  # below the stack pointer: old frames
            if vb - va == shift and flash0 <= va <= flash1:
                pointers[a] = va
            elif (vb - va != shift or not temp0 <= va < TEMP_END) and base != EMUDATA:
                fail("the word at 0x%08x differs and is no arena pointer: 0x%08x 0x%08x" % (a, va, vb))
    reg_ptrs = []
    for group in ("core", "fpu"):
        for r, va in snap.head[group].items():
            vb = other.head[group][r]
            if va != vb:
                if vb - va != shift or not flash0 <= va <= flash1:
                    fail("register %s differs and is no flash pointer: 0x%x 0x%x" % (r, va, vb))
                reg_ptrs.append((group, r, va))

    # each block's data: without BRender's resource header and the padding after it
    apart = {}  # CARMA_RES_APART (core/fw/resource.c): block -> (its data's address, their size)
    for u in graph.units:
        if u.name == ".bss.apart" and u.obj.endswith("core/fw/resource.o"):
            table = snap.word(u.addr)
            for bucket in range(4096):
                h = snap.word(table + 4 * bucket)
                while h:
                    h, user, block, size = (snap.word(h), snap.word(h + 4), snap.word(h + 8),
                                            ((snap.word(h + 24) & 0xFFFFFF) << 2) - RES_HEADER)
                    if size:
                        apart[block] = user, size
    data = []  # (offset of the data in the block, its size)
    for a, z in blocks:
        if z and a in apart:
            user, size = apart[a]
            if user < a or user + size > a + z:
                fail("resource at 0x%08x: %d B at 0x%08x in a block of %d" % (a, size, user, z))
            data.append((user - a, size))
        elif z >= RES_HEADER and snap.word(a + 16) == a and snap.word(a + 20) == RES_MAGIC:
            rsize = (snap.word(a + 12) & 0xFFFFFF) << 2  # header and data, rounded up to 4
            pad = z - rsize  # BrResAllocate adds the class alignment less 4
            if pad < 0 or (pad + 4) & (pad + 3):
                fail("resource block at 0x%08x: size %d, resource size %d" % (a, z, rsize))
            data.append((((a + RES_HEADER + pad + 3) & ~(pad + 3)) - a, rsize - RES_HEADER))
        else:
            data.append((0, z))

    def resolve(v):
        """The block a pointer means and the offset in it; None if none."""
        t = block_at(v)
        if t is None or v - blocks[t][0] < data[t][0]:
            # no pointer but the lists' links points to a header: this one is just past the end of
            # the block before (a resource of no bytes, BrResAllocate(NULL, 0, BR_MEMORY_DRIVER))
            t = block_at(v - 1)
            if t is None or v != blocks[t][0] + blocks[t][1]:
                return None
        return t, v - blocks[t][0]

    def in_header(a):
        """Is the word at a one of the list links in the header of a resource in RAM?"""
        base, blob = snap.region(a)
        for h in (a, a - 4, a - 8):
            o = h - base
            if o >= 0 and o + RES_HEADER <= len(blob) and struct.unpack_from("<II", blob, o + 16) == (h, RES_MAGIC):
                return True
        return False

    edges = [[] for _ in blocks]  # (offset in the source, target block, offset in it)
    links = set()  # words outside the flash data that are such list links
    for a, v in pointers.items():
        t = resolve(v)
        if flash0 <= a < flash1:
            s = block_at(a)
            if s is None:
                fail("a pointer outside the blocks at 0x%08x" % a)
            off = a - blocks[s][0]
            if off < data[s][0]:
                continue  # the header's links
            if t is not None:
                edges[s].append((off,) + t)
        elif in_header(a):
            links.add(a)
            continue
        if t is None and v != flash1:
            fail("0x%08x points between blocks or to a resource header (0x%08x)" % (a, v))

    # What the race can reach. Nodes: ("b", block), ("u", unit of the link: a static variable or
    # constant).
    seen, todo, parent = set(), [], {}
    strings = Strings(graph, elf)

    def reach(node, why):
        if node not in seen:
            seen.add(node)
            parent[node] = why
            todo.append(node)

    def reach_word(a, w, why):
        """A word of memory: a pointer into the flash data, or maybe one to a static variable."""
        if a in pointers:
            if a not in links and w != flash1:
                reach(("b", resolve(w)[0]), why)
        elif w and a not in links:
            u = graph.at(w)
            if u is not None and u.out not in outside:
                reach(("u", u), why)
                if ".str1." in u.name:
                    for t in strings.holding(w):
                        reach(("u", t), why)

    for u in graph.all:
        if u.out in code:
            for t in graph.refs(u):
                if t.out not in outside:
                    reach(("u", t), ("code", u.name))
    # the RAM (and CCM) outside the static variables: the heap and the live stack
    spans = {}  # the static variables' sections
    for u in graph.units:
        lo, hi = spans.get(u.out, (u.addr, u.addr))
        spans[u.out] = min(lo, u.addr), max(hi, u.addr + u.size)
    zero = bytes(4096)
    for base, blob in snap.regions.items():
        if 0x08000000 <= base < 0x10000000 or base == temp0 or base == EMUDATA and ".emu_data" in outside:
            continue  # the flash, the emulator-only arena, the printer's ELF's builder
        inside = sorted((lo, hi) for lo, hi in spans.values() if base <= lo < base + len(blob))
        inside.append((stack_low, sp))
        for p in range(0, len(blob), 4096):
            page = blob[p:p + 4096]
            if page == zero:
                continue
            for i, w in enumerate(struct.unpack("<%dI" % (len(page) // 4), page)):
                a = base + p + 4 * i
                if w and not any(lo <= a < hi for lo, hi in inside):
                    reach_word(a, w, ("stack" if sp <= a < stack_top else "heap", "0x%08x" % a))
    for group, r, v in reg_ptrs:
        if v != flash1:
            reach(("b", resolve(v)[0]), ("register", r))
    while todo:
        node = todo.pop()
        kind, x = node
        if kind == "u":
            base, blob = snap.region(x.addr)
            if blob is None or x.out in (".rodata", ".board_data"):
                for t in graph.refs(x):  # constants: as linked
                    if t.out not in outside:
                        reach(("u", t), node)
            else:
                for a in range((x.addr + 3) & ~3, x.addr + x.size - 3, 4):
                    reach_word(a, struct.unpack_from("<I", blob, a - base)[0], node)
        else:
            for off, t, o in edges[x]:
                reach(("b", t), node)
            if cls[seqs[x]] != "BR_MEMORY_PIXELS":
                a = blocks[x][0] + data[x][0]
                base, blob = snap.region(a)
                for (w,) in struct.iter_unpack("<I", blob[a - base:a - base + (data[x][1] & ~3)]):
                    if w:
                        reach_word(0, w, node)
    live = sorted(x for kind, x in seen if kind == "b")
    if "--keep-dead" in opts:
        live = list(range(len(blocks)))

    # equal blocks kept once: a partition by contents, refined by what the pointers point to
    base, arena = snap.region(flash0)
    rep = {i: i for i in live}
    if "--no-merge" not in opts:
        colour = {}
        for i in live:
            a = blocks[i][0] - base + data[i][0]
            raw = bytearray(arena[a:a + data[i][1]])
            for off, t, o in edges[i]:
                raw[off - data[i][0]:off - data[i][0] + 4] = bytes(4)
            own = b"" if cls[seqs[i]] in MERGE else b"%d" % i
            colour[i] = hashlib.md5(cls[seqs[i]].encode() + b":" + own + b":" + bytes(raw)).digest()
        n = len(set(colour.values()))
        while True:
            new = {}
            for i in live:
                h = hashlib.md5(colour[i])
                for off, t, o in edges[i]:
                    h.update(b"%d>" % (off - data[i][0]) + colour[t] + b"+%d" % (o - data[t][0]))
                new[i] = h.digest()
            colour = new
            m = len(set(colour.values()))
            if m == n:
                break
            n = m
        first = {}
        for i in live:
            rep[i] = first.setdefault(colour[i], i)

    # the new layout
    new_addr, pos = {}, flash0
    for i in live:
        if rep[i] == i:
            pos = (pos + 3) & ~3
            new_addr[i] = pos
            pos += data[i][1]
    packed_end = (pos + 3) & ~3

    def moved(t, o):
        return new_addr[rep[t]] + o - data[t][0] if t in rep else GONE + (o & 0xFFC)

    def relocate(v):
        return packed_end if v == flash1 else moved(*resolve(v))  # the end: the allocator's next address

    packed = bytearray(flash1 - flash0)
    for i in live:
        if rep[i] == i:
            a, d, n = blocks[i][0] - base, data[i][0], data[i][1]
            raw = bytearray(arena[a + d:a + d + n])
            for off, t, o in edges[i]:
                struct.pack_into("<I", raw, off - d, moved(t, o))
            packed[new_addr[i] - flash0:new_addr[i] - flash0 + n] = raw
    for a, v in pointers.items():
        if not flash0 <= a < flash1:
            snap.put(a, GONE if a in links else relocate(v))
    for group, r, v in reg_ptrs:
        snap.head[group][r] = relocate(v)
    arena[flash0 - base:flash1 - base] = packed
    snap.head["flash_data"] = [flash0, packed_end]
    snap.head["flash_end"] = packed_end
    snap.save(out_path)

    # what it came to
    before, after = collections.Counter(), collections.Counter()
    dead_n = dead_z = merged_n = merged_z = 0
    for i, (a, z) in enumerate(blocks):
        c = cls[seqs[i]]
        before[c] += z
        if i not in rep:
            dead_n += 1
            dead_z += z
        elif rep[i] != i:
            merged_n += 1
            merged_z += z
        else:
            after[c] += data[i][1]
    kept = [i for i in live if rep[i] == i]
    print("pack_flash: %d blocks, %d B -> %d blocks, %d B: %d out of the race's reach (%d B), %d equal to "
          "another (%d B), %d B of resource headers, padding and alignment" % (
              len(blocks), flash1 - flash0, len(kept), packed_end - flash0, dead_n, dead_z, merged_n, merged_z,
              (flash1 - flash0) - dead_z - merged_z - (packed_end - flash0)))
    for c, z in before.most_common():
        if z >= 1000:
            print("pack_flash:   %-28s %8d -> %8d B" % (c, z, after[c]))
    if "--unused" in opts:
        emu, todo = set(), [u for u in graph.all if u.out in (".emu_text", ".emu_libtext")]
        while todo:
            for t in graph.refs(todo.pop()):
                if t.out not in NOT_ON_PRINTER and t not in emu:
                    emu.add(t)
                    todo.append(t)
        used = {(u.obj, u.name) for kind, u in seen if kind == "u"}
        lines, size = [], collections.Counter()
        for u in graph.all:
            if u.out in (".rodata", ".flashdata", ".data", ".bss") and u.size and (u.obj, u.name) not in used \
                    and ".cst" not in u.name:
                lines.append("%s %s %d %s %s\n" % ("emu" if u in emu else "loader", u.out, u.size, u.name, u.obj))
                size[u.out] += u.size
        with open(opts["--unused"], "w") as f:
            f.writelines(sorted(set(lines)))
        print("pack_flash: static variables and constants the race does not reach: " + ", ".join(
            "%s %d B" % x for x in sorted(size.items())))
    if "--list" in opts:
        with open(opts["--list"], "w") as f:
            for i, (a, z) in enumerate(blocks):
                q = seqs[i]
                what = "out" if i not in rep else ("same as %d" % seqs[rep[i]] if rep[i] != i else
                                                   "0x%08x %d" % (new_addr[i], data[i][1]))
                chain, node = [], ("b", i)
                while node in parent and len(chain) < 6:
                    node = parent[node]
                    if node[0] == "b":
                        chain.append("%s %d" % (cls[seqs[node[1]]], seqs[node[1]]))
                    elif node[0] == "u":
                        chain.append(node[1].name)
                    else:
                        chain.append("%s %s" % node)
                        break
                f.write("%d %s %d %s | %s | %s\n" % (q, cls[q], z, src[q], what, " <- ".join(chain)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
