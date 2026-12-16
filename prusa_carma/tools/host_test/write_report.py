#!/usr/bin/env python3
"""What a race writes: the PC test's write tracking (port/mem_track.c, carma_port.h) resolved.

  python3 tools/host_test/write_report.py build/host/<run>/run.log build/host/carmahost [TAG]
      [--profile FILE]

Reads the "write", "wwriter" and "wblk" lines of the run (the heap frozen by the script's
"freeze" step, the report at its next "mem" step, TAG = that step's tag, default the last one),
resolves the addresses with addr2line and prints:
  - per allocation site (the first function outside the allocators): bytes frozen, bytes in the
    pages written afterwards, blocks;
  - per writer (the function whose store hit a frozen page first): pages, blocks;
  - totals: what has to be RAM (written pages, rounded up to whole blocks: a block is either in
    RAM or in flash) and what could stay read-only.
--profile FILE writes the allocation numbers of the written blocks, for carmahost
--write-enforce FILE (a run that freezes the other blocks only: its writes are the misses).
With --write-statics in the run ("wspage" lines): the static variables on written pages
(written, an upper bound: a page holds several) and the others (never written); --arm ELF
(build/arm/probe.elf) sizes them as the printer build has them (the variables both builds
have, i.e. the game's and BRender's, not the PC test's); --statics-list FILE writes the names
of the never-written ones (not GCC's numbered static locals) for tools/emu/flashdata.py.
"""
import collections
import subprocess
import sys

ALLOCATORS = {
    "wt_alloc", "carma_alloc", "BrStdlibAllocate", "BrMemAllocate", "BrMemCalloc",
    "BrResAllocate", "BrResStrDup", "BrMemStrDup", "DRStdlibAllocate", "BrScratchAllocate",
    "BrScratchStringSize", "BrMemAllocateNoCheck", "BrResStrDupImpl", "_BrResAllocate",
    "BrRegistryNew", "BrRegistryAdd", "BrRegistryAddMany", "BrRegistryAddStatic",
    "BrNewList", "BrSimpleNewList", "BrMemCalloc", "BrObjectContainerAddFront",
    "ObjectContainerAddFront", "BrObjectListAllocate", "_M_br_object_container_addFront",
    "BrTVTemplateAllocate", "BrTokenCreate", "AllocateTokens",
}


def resolve(binary, addrs):
    addrs = sorted(a for a in addrs if a)
    names = {0: ("?", "?")}
    if not addrs:
        return names
    out = subprocess.run(["addr2line", "-f", "-s", "-e", binary] + ["0x%x" % a for a in addrs],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    for i, a in enumerate(addrs):
        names[a] = (out[2 * i], out[2 * i + 1].split(" ")[0])
    return names


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    log, binary = sys.argv[1], sys.argv[2]
    rest = sys.argv[3:]
    profile = None
    arm = None
    statics_list = None
    if "--statics-list" in rest:
        statics_list = rest[rest.index("--statics-list") + 1]
        rest = [r for r in rest if r not in ("--statics-list", statics_list)]
    if "--arm" in rest:
        arm = rest[rest.index("--arm") + 1]
        rest = [r for r in rest if r not in ("--arm", arm)]
    if "--profile" in rest:
        profile = rest[rest.index("--profile") + 1]
        rest = [r for r in rest if r not in ("--profile", profile)]
    want = rest[0] if rest else None
    blocks, writers, summary, seqs, wspages = [], [], [], [], []
    tags = []
    with open(log, errors="replace") as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == "wblk":
                blocks.append([p[1]] + p[3:])   # without the seq number
                seqs.append((p[1], int(p[2]), int(p[6])))
                if p[1] not in tags:
                    tags.append(p[1])
            elif p[0] == "wspage":
                wspages.append((p[1], int(p[2], 16), int(p[3], 16)))
            elif p[0] == "wwriter" and p[2] != "overflow":
                writers.append(p[1:])
            elif p[0] == "write" and len(p) > 2 and p[2] == "frozen":
                summary.append(line.rstrip())
    if not blocks:
        print("no wblk lines (run with --write-track and a script with freeze and a later mem)")
        return 1
    tag = want or tags[-1]
    blocks = [b for b in blocks if b[0] == tag]
    writers = [w for w in writers if w[0] == tag]
    if profile:
        with open(profile, "w") as f:
            for t, seq, wpages in seqs:
                if t == tag and wpages:
                    f.write("%d\n" % seq)
        print("profile: %s (the seq numbers of the blocks written after the freeze)" % profile)

    addrs = set()
    for b in blocks:
        addrs.update(int(x, 16) for x in b[6:23])
    for w in writers:
        addrs.add(int(w[1], 16))
    names = resolve(binary, addrs)

    def site_of(b):
        for x in b[7:15]:
            fn, loc = names.get(int(x, 16), ("?", "?"))
            if fn not in ALLOCATORS and fn != "?":
                return "%s (%s)" % (fn, loc)
        return "?"

    by_site = collections.defaultdict(lambda: [0, 0, 0, 0, 0, collections.Counter()])
    tot_f = tot_w = tot_wb = 0
    for b in blocks:
        cls, size, pages, wpages = b[1], int(b[2]), int(b[3]), int(b[4])
        written = min(wpages * 4096, size)
        s = by_site[(cls, site_of(b))]
        s[0] += size
        s[1] += written
        s[2] += 1
        s[3] += 1 if wpages else 0
        s[4] += size if wpages else 0
        if wpages:
            chain = [names.get(int(x, 16), ("?", "?"))[0] for x in [b[6]] + b[15:23]]
            chain = [c for c in chain if c != "?"]
            s[5][" < ".join(chain[:4])] += 1
        tot_f += size
        tot_w += written
        tot_wb += size if wpages else 0

    print("\n".join(summary))
    print()
    print("Frozen %d B in %d blocks; written afterwards: %d B in the written pages, %d B in the"
          " written blocks (RAM if whole blocks); never written: %d B" %
          (tot_f, len(blocks), tot_w, tot_wb, tot_f - tot_wb))
    print()
    print("Allocation sites with writes (class, site: frozen B, written pages B, written blocks"
          " B, blocks written/all, writers):")
    rows = sorted(by_site.items(), key=lambda kv: -kv[1][4])
    for (cls, site), s in rows:
        if s[3] == 0:
            continue
        print("  %-26s %-48s %8d %8d %8d %5d/%-5d" % (
            cls, site[:48], s[0], s[1], s[4], s[3], s[2]))
        for chain, n in s[5].most_common(4):
            print("      %4dx %s" % (n, chain))
    print()
    print("Biggest never-written allocation sites (class, site: B, blocks):")
    rows = sorted(by_site.items(), key=lambda kv: -(kv[1][0] - kv[1][4]))
    for (cls, site), s in rows[:40]:
        print("  %-26s %-48s %8d %5d" % (cls, site[:48], s[0] - s[4], s[2] - s[3]))
    print()
    print("Writers (function: pages, blocks):")
    agg = collections.defaultdict(lambda: [0, 0, ""])
    for w in writers:
        fn, loc = names.get(int(w[1], 16), ("?", "?"))
        a = agg[fn]
        a[0] += int(w[3])
        a[1] += int(w[5])
        a[2] = loc
    for fn, a in sorted(agg.items(), key=lambda kv: -kv[1][0]):
        print("  %-40s %-28s %6d %6d" % (fn, a[2], a[0], a[1]))
    if wspages:
        statics(binary, [(o, w) for t, o, w in wspages if t == tag], arm, statics_list)
    return 0


def nm_objects(elf):
    """{name: (address, size)} of the data and bss objects of an ELF."""
    out = subprocess.run(["nm", "-S", "--defined-only", elf], capture_output=True, text=True,
                         check=True).stdout
    objs = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "dDbB":
            objs[p[3]] = (int(p[0], 16), int(p[1], 16))
    return objs


def statics(binary, pages, arm, statics_list=None):
    written = {o for o, w in pages}
    writer_of = {o: w for o, w in pages}
    objs = nm_objects(binary)
    arm_objs = nm_objects(arm) if arm else None
    wnames, rnames = [], []
    for name, (addr, size) in objs.items():
        first, last = addr & ~4095, (addr + max(size, 1) - 1) & ~4095
        hit = [pg for pg in range(first, last + 4096, 4096) if pg in written]
        (wnames if hit else rnames).append((name, size, hit))
    def size_of(name, size):
        if arm_objs is None:
            return size
        return arm_objs[name][1] if name in arm_objs else 0
    if statics_list:
        with open(statics_list, "w") as f:
            for n, s, h in sorted(rnames):
                if size_of(n, s) and "." not in n:
                    f.write("%s %d\n" % (n, size_of(n, s)))
        print("never-written variables listed in %s" % statics_list)
    wsum = sum(size_of(n, s) for n, s, h in wnames)
    rsum = sum(size_of(n, s) for n, s, h in rnames)
    print()
    print("Static variables (%s sizes): on written pages %d B (%d variables), never written %d B "
          "(%d variables)" % ("printer build" if arm else "this build", wsum,
                              sum(1 for n, s, h in wnames if size_of(n, s)), rsum,
                              sum(1 for n, s, h in rnames if size_of(n, s))))
    names = resolve(binary, set(writer_of.values()))
    print("Biggest variables on written pages (B, first writer of the page):")
    for n, s, h in sorted(wnames, key=lambda x: -size_of(x[0], x[1]))[:40]:
        if size_of(n, s):
            print("  %-32s %7d  %s" % (n, size_of(n, s), names.get(writer_of[h[0]], ("?",))[0]))
    print("Biggest never-written variables (B):")
    for n, s, h in sorted(rnames, key=lambda x: -size_of(x[0], x[1]))[:40]:
        if size_of(n, s):
            print("  %-32s %7d" % (n, size_of(n, s)))


if __name__ == "__main__":
    sys.exit(main())
