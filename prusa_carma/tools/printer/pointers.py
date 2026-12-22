#!/usr/bin/env python3
"""Pointers in the printer's image to functions which are not in it.

  python3 tools/printer/pointers.py ELF LIST SNAPSHOT...

The image holds the functions which a PC drive entered and those they call by name (callees.py). One
that is called only through a pointer - the end of a power-up, a rasteriser for one size of texture - and
that no drive met is not there; on the printer the call is skipped (port/xb_log.c) and the thing silently
does not happen. This goes through the image's code, constants and flash data and through the race's RAM
(SNAPSHOT: the packed snapshots of tools/emu/pack_flash.py) and lists every pointer to such a function,
by the table, function or variable it stands in ("race data": a block of the game's heap).

LIST (tools/printer/not_called.txt): lines "WHERE : FUNCTION", two regular expressions, for pointers the
printer never calls through, under a comment that says why. Exit 1 for any other; put the function into
tools/printer/printer_code.txt then, or a line with its reason into LIST.
"""
import bisect
import collections
import os
import re
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_image  # noqa: E402


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    elf = build_image.Elf(sys.argv[1])
    start, end, arena = (elf.symbols[s] for s in ("g_vectors", "__flash_end", "__fd_arena_start"))
    allowed = []
    for n, line in enumerate(open(sys.argv[2]), 1):
        line = line.split("#")[0].strip()
        if line:
            where, function = line.split(" : ")
            allowed.append((re.compile(where.strip()), re.compile(function.strip()), n))

    outside, objects = {}, []
    for line in subprocess.run(["arm-none-eabi-nm", "-S", sys.argv[1]], capture_output=True, text=True,
                               check=True).stdout.splitlines():
        p = line.split()
        if len(p) == 4:
            a, size, kind = int(p[0], 16), int(p[1], 16), p[2]
            name = re.sub(r"\.(constprop|isra|part|cold|lto_priv)(\.\d+)*|\.\d+$", "", p[3])
            if kind in "tTwW" and a >= end:
                outside[a & ~1] = name
            objects.append((a & ~1, a + size, name))
    objects.sort()
    starts = [o[0] for o in objects]

    def owner(a):
        i = bisect.bisect_right(starts, a) - 1
        return objects[i][2] if i >= 0 and a < objects[i][1] else "race data"

    found = collections.defaultdict(collections.Counter)

    def scan(base, data):
        base, data = (base + 3) & ~3, data[-base & 3:]
        for i, (word,) in enumerate(struct.iter_unpack("<I", data[:len(data) & ~3])):
            if word & 1 and word - 1 in outside:
                found[owner(base + 4 * i)][outside[word - 1]] += 1

    for a, d in elf.segments:
        lo, hi = max(a, start), min(a + len(d), arena)
        if lo < hi:
            scan(lo, d[lo - a:hi - a])
    for path in sys.argv[3:]:
        snap = build_image.Snapshot(path)
        flash_end = snap.head.get("flash_end") or snap.word(elf.symbols["fd_next"])
        ram_end = snap.word(elf.symbols["race_base"]) + 8
        for lo, hi in ((elf.symbols["__flashdata_start__"], (flash_end + 7) & ~7),
                       (elf.symbols["__game_ram_start__"], ram_end),
                       (0x10000000, elf.symbols["_eccm"])):
            if lo < hi:
                scan(lo, snap.read(lo, hi))

    used, bad, known = set(), 0, 0
    for where in sorted(found):
        new = []
        for f in sorted(found[where]):
            rules = [n for w, r, n in allowed if w.fullmatch(where) and r.fullmatch(f)]
            used.update(rules[:1])
            known += bool(rules)
            new += [] if rules else [f]
        bad += len(new)
        if new:
            print("not in the image, but %s points to: %s" % (where, " ".join(new)))
    idle = [str(n) for _, _, n in allowed if n not in used]
    print("pointers: %d to functions outside the image, %d unexplained%s" % (
        known + bad, bad, "; lines of the list without use: " + " ".join(idle) if idle else ""))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
