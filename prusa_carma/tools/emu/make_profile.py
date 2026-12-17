#!/usr/bin/env python3
"""The snapshot builder's placement profile from a PC test run (HANDOFF.md, phase C).

  python3 tools/emu/make_profile.py RUN.LOG PROFILE [--ram CLASS,...] [--temp CLASS,...]

RUN.LOG: build/host/carmahost with --write-track --alloc-log and a script with a freeze step
and a final mem ... quit (the "alloc", "free", "write freeze" and "wblk" lines). PROFILE gets one
byte per allocation number up to the freeze: 'T' if the block was freed again before the freeze
or the rules say a race does not use it ("temp" lines: the PC's screens) and it was not
written (an emulator-only arena), 'R' if the race wrote it afterwards, the rules by kind marked it
("ram" lines, port/host_probe.c: pedestrians, skid marks, gibs, non-car objects and their list
neighbours, the shadow, the cars), freed it afterwards (a block that
comes and goes moves: on the M4 the same model may be prepared again in place, floats round
differently) or its class is listed with --ram (the printer's RAM), else 'O' (the flash data
region: read-only once the race runs). The PC
test and the M4 build allocate in the same order (port/carma_rand.c), so the numbers fit both.
"""
import collections
import sys


def main():
    args = [a for a in sys.argv[1:]]
    ram_classes = set()
    if "--ram" in args:
        i = args.index("--ram")
        ram_classes = set(args[i + 1].split(","))
        del args[i:i + 2]
    temp_classes = set()  # --temp: classes a race should not use at all (a try: misses tell)
    if "--temp" in args:
        i = args.index("--temp")
        temp_classes = set(args[i + 1].split(","))
        del args[i:i + 2]
    if len(args) != 2:
        print(__doc__)
        return 2
    log, out = args
    cls, freed, freed_later, written, frozen_at = {}, set(), set(), set(), None
    temp = set()
    keep = set()
    with open(log, errors="replace") as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == "alloc" and len(p) == 4 and frozen_at is None:
                cls[int(p[1])] = p[2]
            elif p[0] == "free" and len(p) == 2:
                (freed if frozen_at is None else freed_later).add(int(p[1]))
            elif p[0] == "write" and len(p) > 1 and p[1] == "freeze":
                frozen_at = max(cls) if cls else 0
            elif p[0] == "wblk" and int(p[6]) > 0:
                written.add(int(p[2]))
            elif p[0] == "ram" and len(p) == 2:
                written.add(int(p[1]))  # port/host_probe.c's rules by kind
            elif p[0] == "temp" and len(p) == 2:
                temp.add(int(p[1]))  # the rules: not used by a race (the PC's screens)
            elif p[0] == "keep" and len(p) == 2:
                keep.add(int(p[1]))  # the rules: read by a race though its class is --temp
    if frozen_at is None:
        print("no freeze in %s (--write-track, a script with freeze)" % log)
        return 1
    prof = bytearray()
    counts = collections.Counter()
    temp |= set(q for q, c in cls.items() if c in temp_classes and q not in keep)
    for seq in sorted(temp & (written | freed_later)):
        print("%s: %d is marked temp but the race writes or frees it: kept in RAM" % (log, seq))
    for seq in range(1, frozen_at + 1):
        if seq in freed or (seq in temp and seq not in written and seq not in freed_later):
            c = "T"
        elif seq in written or seq in freed_later or cls.get(seq) in ram_classes:
            c = "R"
        else:
            c = "O"
        prof.append(ord(c))
        counts[c] += 1
    with open(out, "wb") as f:
        f.write(bytes(prof))
    print("%s: %d allocations: %d RAM, %d flash, %d freed while loading" % (
        out, frozen_at, counts["R"], counts["O"], counts["T"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
