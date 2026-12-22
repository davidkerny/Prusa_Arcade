#!/usr/bin/env python3
"""The flash data a race never reads: candidates to leave the printer's image.

  python3 tools/host_test/read_report.py PROFILE RUN.LOG [RUN.LOG ...] [--blocks TEXT]

RUN.LOGs: drives of the PC test (build/host/carmahost) with --read-track --alloc-log and
--freeze-at-start: the "alloc", "file" and "rblk" lines (port/mem_track.c: every block of the race
start inaccessible until the race reads it). PROFILE: tools/emu/make_profile.py's, for the blocks
it puts in flash ('O'). Prints, over all the drives together, the flash blocks no drive read, by
memory class and by the file read before the block was allocated (as the flash data by file is
counted), then each class's total. --blocks TEXT lists the never-read blocks whose class or file
holds TEXT. A block no drive read is not yet one a race cannot read: a rule by kind
(port/host_probe.c carma_snapshot_rules()) needs the reason, and make snapshot-check proves it.
"""
import collections
import sys


def main():
    args = sys.argv[1:]
    text = None
    if "--blocks" in args:
        i = args.index("--blocks")
        text = args[i + 1]
        del args[i:i + 2]
    if len(args) < 2:
        print(__doc__)
        return 2
    prof = open(args[0], "rb").read()
    cls, size, src, read = {}, {}, {}, {}
    for n, log in enumerate(args[1:]):
        cur, frozen = "-", False
        with open(log, errors="replace") as f:
            for line in f:
                p = line.split()
                if not p:
                    continue
                if p[0] == "file" and len(p) == 3:
                    cur = p[2]
                elif p[0] == "write" and len(p) > 1 and p[1] == "freeze":
                    frozen = True
                elif p[0] == "alloc" and len(p) == 4 and n == 0 and not frozen:
                    cls[int(p[1])], size[int(p[1])], src[int(p[1])] = p[2], int(p[3]), cur
                elif p[0] == "rblk":
                    read[int(p[2])] = max(read.get(int(p[2]), 0), int(p[3]))
    flash = [q for q in cls if q <= len(prof) and prof[q - 1] == ord("O")]
    never = [q for q in flash if read.get(q, 0) == 0]
    print("flash data: %d B in %d blocks; never read in %d drives: %d B in %d blocks" % (
        sum(size[q] for q in flash), len(flash), len(args) - 1, sum(size[q] for q in never), len(never)))
    if text is not None:
        for q in sorted(never):
            if text in cls[q] or text in src[q]:
                print("%6d %-26s %7d %s" % (q, cls[q], size[q], src[q]))
        return 0
    for name, key in (("class", cls), ("file", src)):
        tot, nev, cnt = collections.Counter(), collections.Counter(), collections.Counter()
        for q in flash:
            tot[key[q]] += size[q]
        for q in never:
            nev[key[q]] += size[q]
            cnt[key[q]] += 1
        print("\nby %s: never read B, blocks, of flash B" % name)
        for k, v in nev.most_common():
            print("  %-46s %8d %5d %8d" % (k, v, cnt[k], tot[k]))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except BrokenPipeError:
        sys.exit(1)
