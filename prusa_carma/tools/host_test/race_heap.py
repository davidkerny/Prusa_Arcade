#!/usr/bin/env python3
"""race_heap.py BYTES LOG...: PC drives (carmahost --alloc-log) through the printer's race heap.

A drive's allocations from the race start on ("race starting" in the log) go through what
port/xb_heap.c does on the printer: first fit in BYTES bytes, 8-byte headers, neighbours joined when
freed. The PC has memory without end and never notices; the printer stops with "Out of memory". Prints
a line per drive: allocations, the most in use, what the printer would have refused. Exit code 1 if it
would have refused any, or if the race still allocates after its first frames (what grows while the
race runs, port/printer_view.c carma_race_reserve(), ends a long drive and not a short one).
"""
import re
import sys

LATE = 300  # frames: from then on a race lives from what it has


def drive(path, size):
    blocks = [[size - 8, None]]  # payload, allocation number or None
    started, frame, use, peak, count, refused, late = False, 0, 0, 0, 0, [], []
    first = 0
    for line in open(path, errors="replace"):
        m = re.match(r"race starting at frame (\d+)", line)
        if m:
            started, first = True, int(m[1])
        if not started:
            continue
        m = re.match(r"hud message frame (\d+)", line)
        if m:
            frame = int(m[1]) - first
        m = re.match(r"alloc (\d+) (\S+) (\d+)", line)
        if m:
            count += 1
            need = (int(m[3]) + 7) & ~7 or 8
            if frame > LATE:
                late.append("%s %s B after frame %d" % (m[2], m[3], frame))
            for i, b in enumerate(blocks):
                if b[1] is None and b[0] >= need:
                    if b[0] >= need + 16:
                        blocks.insert(i + 1, [b[0] - need - 8, None])
                        b[0] = need
                    b[1] = m[1]
                    use += b[0]
                    peak = max(peak, use)
                    break
            else:
                refused.append("%s %s B after frame %d" % (m[2], m[3], frame))
            continue
        m = re.match(r"free (\d+)", line)
        if m:
            for i, b in enumerate(blocks):
                if b[1] == m[1]:
                    b[1] = None
                    use -= b[0]
                    for k in (i, i - 1):  # join the free one behind, then the one in front
                        if 0 <= k < len(blocks) - 1 and blocks[k][1] is None and blocks[k + 1][1] is None:
                            blocks[k][0] += 8 + blocks[k + 1][0]
                            del blocks[k + 1]
                    break
    if not started:
        raise SystemExit("race_heap: no race in %s" % path)
    return count, peak, refused, late


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    size, bad = int(sys.argv[1]), 0
    for path in sys.argv[2:]:
        count, peak, refused, late = drive(path, size)
        print("race heap: %s: %d allocations, at most %d B of %d, refused %d, late %d%s" % (
            path, count, peak, size, len(refused), len(late), "".join("; " + x for x in (refused or late)[:3])))
        bad += len(refused) + len(late)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
