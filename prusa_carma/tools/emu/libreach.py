#!/usr/bin/env python3
"""Which C library code a race can reach (HANDOFF.md, phase C: the code split).

  python3 tools/emu/libreach.py ELF MAP NAMES.TXT OUT.TXT [--check] [--whole REGEX] [SNAPSHOT ...]

ELF and MAP: an emulated build (snapshot_check.sh's emu-plain, all code in .text, or a split
one). NAMES.TXT: the functions a race enters (racecode.txt, the union over the drives). OUT.TXT
gets one line per library member (newlib, libm, libgcc, librdimon: "ARCHIVE MEMBER") that the
race can reach; racecode.py then keeps only those in the image's .text, the rest of the library
goes to the emulator's memory (.loadertext, .emu_libtext). --check (on the split build, with
its snapshots): every reachable library member must be in .text; each one elsewhere is a
"libmiss" line and the exit status 1. --whole REGEX: every function of the objects whose path matches is a root too (the
printer's board layer in make printer-elf: no drive of the PC test runs it).

Reachable means, starting from the race's functions, the platform layer's functions a race
enters (port/, in NAMES.TXT too) and the stack at the snapshot point, through every call or
branch (bl, b, cbz, ...) and every literal-pool word holding a code address, into library code
and on through it (the functions on the stack at the snapshot point stay in the image, but what
they call is not followed: after a restore they only return, and main's argument parsing would
otherwise keep the whole scanf family); also every library function whose address is a word in the image's data
(.rodata, .data: tables of function pointers) or in the RAM of a snapshot (pointers set while
loading, such as stdio's read and write hooks in a FILE). A loader function a race could call
in a branch no drive took is not followed: it is not in the image either, and a call into it is
a miss of the code split itself. Static, so a library function only a rare branch of race code
calls stays in the image; the protected restores (run.py --protect) check the rest.
"""
import bisect
import json
import re
import struct
import subprocess
import sys
import zlib

STACK = ["carma_race_starting", "DoGame", "DoProgram", "GameMain", "original_main", "main"]
# the PC test's quit path (port/plat_host.c): every drive ends there, the coverage does not see it
QUIT = ["end_run"]
LIB_RE = re.compile(r"([^/\s]+\.a)\(([^)]+)\)$")
# tools/emu/run.py's memory map: the emulator-only arena and the printer's ELF's builder's data
TEMP_BASE, EMUDATA = 0x30000000, 0x34000000


def units_from_map(path, sections=(".text", ".loadertext", ".emu_libtext")):
    """The code's input sections: (start, size, object) sorted by start."""
    units = []
    lines = open(path, errors="replace").read().split("\n")
    i = next(k for k, l in enumerate(lines) if l.startswith("Linker script and memory map"))
    out = None
    while i < len(lines):
        l = lines[i]
        m = re.match(r"^(\.[\w.]+)\s", l) or re.match(r"^(\.[\w.]+)$", l)
        if m:
            out = m.group(1)
        if out in sections:
            m = re.match(r"^ (\.text[\w.]*)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)", l)
            if not m:
                m2 = re.match(r"^ (\.text[\w.]*)$", l)
                if m2 and i + 1 < len(lines):
                    m = re.match(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)", lines[i + 1])
                    if m:
                        start, size, obj = int(m.group(1), 16), int(m.group(2), 16), m.group(3)
                        if size:
                            units.append((start, size, obj))
                        i += 2
                        continue
            else:
                start, size, obj = int(m.group(2), 16), int(m.group(3), 16), m.group(4)
                if size:
                    units.append((start, size, obj))
        i += 1
    units.sort()
    return units


def section_range(elf, name):
    out = subprocess.run(["arm-none-eabi-objdump", "-h", elf], capture_output=True, text=True).stdout
    for l in out.split("\n"):
        p = l.split()
        if len(p) >= 6 and p[1] == name:
            return int(p[3], 16), int(p[2], 16), int(p[5], 16)  # vma, size, file offset
    return None


def main():
    if len(sys.argv) < 5:
        print(__doc__)
        return 2
    elf, mapf, names_path, out_path = sys.argv[1:5]
    snaps = sys.argv[5:]
    check = "--check" in snaps
    snaps = [a for a in snaps if a != "--check"]
    whole = None
    if "--whole" in snaps:
        i = snaps.index("--whole")
        whole = re.compile(snaps[i + 1])
        del snaps[i:i + 2]
    units = units_from_map(mapf)
    starts = [u[0] for u in units]

    def unit_of(addr):
        k = bisect.bisect_right(starts, addr) - 1
        if k >= 0 and addr < units[k][0] + units[k][1]:
            return k
        return None

    def is_lib(k):
        return LIB_RE.search(units[k][2]) is not None or units[k][2].endswith("crt0.o") \
            or "crtbegin" in units[k][2] or "crti" in units[k][2] or "crtn" in units[k][2]

    # function symbols
    syms = {}
    nm = subprocess.run(["arm-none-eabi-nm", "--defined-only", elf], capture_output=True, text=True).stdout
    for l in nm.split("\n"):
        p = l.split()
        if len(p) == 3 and p[1] in "Tt":
            syms.setdefault(p[2], int(p[0], 16) & ~1)

    # references between units: branches and literal words in the code
    edges = [set() for _ in units]
    dis = subprocess.Popen(["arm-none-eabi-objdump", "-d", "--section=.text", "--section=.loadertext",
                            "--section=.emu_libtext", elf],
                           stdout=subprocess.PIPE, text=True, bufsize=1 << 20)
    branch = re.compile(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{4}\s?){1,2}\s+(b\w*|cb\w*|blx?)(?:\.w|\.n)?\s+([0-9a-f]+)\s+<")
    word = re.compile(r"^\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+\.word\s+0x([0-9a-f]+)")
    for l in dis.stdout:
        m = branch.match(l)
        if m:
            a, t = int(m.group(1), 16), int(m.group(3), 16)
        else:
            m = word.match(l)
            if not m:
                continue
            a, t = int(m.group(1), 16), int(m.group(3), 16) & ~1
        ka, kt = unit_of(a), unit_of(t)
        if ka is not None and kt is not None and ka != kt:
            edges[ka].add(kt)
    dis.wait()

    # roots: the race's functions and the stack at the snapshot point
    names = [n.strip() for n in open(names_path) if n.strip()] + STACK + QUIT
    roots, stack_units = set(), set()
    for n in STACK:
        if n in syms and unit_of(syms[n]) is not None:
            stack_units.add(unit_of(syms[n]))
    for n in names:
        for s, a in syms.items():
            if s == n or s.startswith(n + "."):  # GCC's clones: NAME.isra.0, NAME.constprop.0
                k = unit_of(a)
                if k is not None:
                    roots.add(k)
    if whole is not None:
        roots |= {k for k, u in enumerate(units) if whole.search(u[2])}
    # library code whose address sits in the image's data or in a snapshot's RAM
    with open(elf, "rb") as f:
        image = f.read()
    datawords = []
    for sec in (".rodata", ".data", ".flashdata", ".init_array", ".fini_array"):
        r = section_range(elf, sec)
        if r:
            vma, size, off = r
            datawords.append(image[off:off + size])
    for path in snaps:
        with open(path, "rb") as f:
            (n,) = struct.unpack("<I", f.read(4))
            head = json.loads(f.read(n))
            sp, stack = head["core"]["SP"], head["stack"][0]
            while True:
                hdr = f.read(8)
                if len(hdr) < 8:
                    break
                base_, length = struct.unpack("<II", hdr)
                blob = zlib.decompress(f.read(length))
                if base_ in (TEMP_BASE, EMUDATA):
                    # not on the printer: the emulator-only arena (inaccessible after a restore), the
                    # variables and the heap of the printer's ELF's builder
                    continue
                if base_ <= stack < base_ + len(blob):
                    # the stack below SP is dead: old return addresses, not pointers
                    blob = blob[:stack - base_] + bytes(sp - stack) + blob[sp - base_:]
                datawords.append(blob)
    # a function pointer holds a function's entry (Thumb bit set); a stale return address left on
    # the stack or in a freed block points into the middle of one and is no root
    entries = set(syms.values())
    data_roots = set()
    for blob in datawords:
        for (v,) in struct.iter_unpack("<I", blob[:len(blob) & ~3]):
            if v & 1 and 0x08000000 <= v < 0x09000000 and (v & ~1) in entries:
                k = unit_of(v & ~1)
                if k is not None and is_lib(k):
                    data_roots.add(k)
    roots |= data_roots

    # closure: through the image's code (race functions, library), not through loader functions
    seen, todo = set(), list(roots)
    race_units = set()
    for n in [n.strip() for n in open(names_path) if n.strip()] + QUIT:
        for s, a in syms.items():
            if (s == n or s.startswith(n + ".")) and unit_of(a) is not None:
                race_units.add(unit_of(a))
    parent = {k: ("data" if k in data_roots else None) for k in roots}
    while todo:
        k = todo.pop()
        if k in seen:
            continue
        seen.add(k)
        if k in stack_units and k not in race_units:
            continue  # on the stack at the snapshot point: it only returns after a restore
        for t in edges[k]:
            if t not in seen and (is_lib(t) or t in roots):
                parent.setdefault(t, k)
                todo.append(t)
    name_of = {}
    for s_, a in syms.items():
        k = unit_of(a)
        if k is not None and (k not in name_of or not s_.startswith("_")):
            name_of[k] = s_

    def chain(k):
        out = []
        while k is not None and k != "data" and len(out) < 12:
            out.append(name_of.get(k, units[k][2].split("/")[-1]))
            k = parent.get(k)
        return " <- ".join(out) + (" <- a pointer in data" if k == "data" else "")

    lib_all = [k for k in range(len(units)) if is_lib(k)]
    keep = sorted(k for k in lib_all if k in seen)
    members = []
    for k in keep:
        m = LIB_RE.search(units[k][2])
        members.append("%s %s" % (m.group(1), m.group(2)) if m else "%s -" % units[k][2].split("/")[-1])
    with open(out_path, "w") as f:
        for line in sorted(set(members)):
            f.write(line + "\n")
    total = sum(units[k][1] for k in lib_all)
    kept = sum(units[k][1] for k in keep)
    if check:
        text = section_range(elf, ".text")
        misses = 0
        for k in keep:
            if not text[0] <= units[k][0] < text[0] + text[1]:
                print("libmiss %s: reachable from the race but not in the image (%s)" % (
                    units[k][2].split("/")[-1], chain(k)))
                misses += 1
        print("libreach check: %d library sections reachable, %d of them out of the image" % (len(keep), misses))
        return 1 if misses else 0
    print("%s: library code %d B in %d sections, a race reaches %d B in %d (%d of them by data "
          "or snapshot words), %d B can leave the image" % (
              out_path, total, len(lib_all), kept, len(keep), len(data_roots & set(keep)), total - kept))
    left = sorted((units[k][1], units[k][2].split("(")[-1].rstrip(")")) for k in lib_all if k not in seen)
    for size, name in left[::-1][:25]:
        print("  out: %6d %s" % (size, name))
    return 0


if __name__ == "__main__":
    sys.exit(main())
