#!/usr/bin/env python3
"""The code a race runs, sized for the M4 (make host-cov, port/func_trace.c).

  python3 tools/host_test/code_report.py build/host-cov/<run>/run.log build/host-cov/carmahost \\
      build/emu/carma.elf [TAG]

Takes the "wfunc" lines (functions entered after the script's freeze step), names them with the
PC binary's symbols, and sums their sizes in the M4 build (build/emu/carma.elf from make emu;
GCC's clones such as foo.constprop.0 count as foo). Prints the totals, then the M4 code that
the race never entered, by object file (its .map): what a printer image could leave to the
snapshot builder (HANDOFF.md, phase C). Functions inlined on the PC but kept on the M4 (or the
other way round) make it approximate. --list FILE writes the entered functions' names (for
tools/emu/racecode.py).
"""
import collections
import re
import subprocess
import sys


def nm(elf, tool="nm", sizes=False):
    args = [tool, "-S"] if sizes else [tool]
    out = subprocess.run(args + ["--defined-only", elf], capture_output=True, text=True,
                         check=True).stdout
    syms = []
    for line in out.splitlines():
        p = line.split()
        if sizes and len(p) == 4 and p[2] in "tTW":
            syms.append((int(p[0], 16), int(p[1], 16), p[3]))
        elif not sizes and len(p) == 3 and p[1] in "tTW":
            syms.append((int(p[0], 16), 0, p[2]))
    return syms


def objects_of(map_path):
    """{function: object file} from a GNU ld map with -ffunction-sections."""
    owner = {}
    sec = None
    with open(map_path) as f:
        for line in f:
            m = re.match(r"^ \.text\.(\S+)\s*(0x[0-9a-f]+\s+0x[0-9a-f]+\s+(\S+))?", line)
            if m:
                sec = m.group(1)
                if m.group(3):
                    owner[sec] = m.group(3)
                    sec = None
                continue
            if sec:
                m = re.match(r"^\s+0x[0-9a-f]+\s+0x[0-9a-f]+\s+(\S+)", line)
                if m:
                    owner[sec] = m.group(1)
                sec = None
    return owner


def base(name):
    return name.split(".")[0]


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    args = sys.argv[1:]
    listing = None
    if "--list" in args:
        i = args.index("--list")
        listing = args[i + 1]
        del args[i:i + 2]
    log, pc_bin, m4_elf = args[0:3]
    want = args[3] if len(args) > 3 else None
    offs, tags = {}, []
    with open(log, errors="replace") as f:
        for line in f:
            p = line.split()
            if len(p) == 3 and p[0] == "wfunc":
                offs.setdefault(p[1], set()).add(int(p[2], 16))
                if p[1] not in tags:
                    tags.append(p[1])
    if not tags:
        print("no wfunc lines (make host-cov, a script with freeze and a final mem ... quit)")
        return 1
    tag = want or tags[-1]
    by_addr = {a: n for a, s, n in nm(pc_bin)}
    entered = {base(by_addr[a]) for a in offs[tag] if a in by_addr}
    if listing:
        with open(listing, "w") as f:
            f.write("".join(n + "\n" for n in sorted(entered)))
    m4 = nm(m4_elf, "arm-none-eabi-nm", sizes=True)
    owner = objects_of(m4_elf.rsplit(".", 1)[0] + ".map")
    total = sum(s for a, s, n in m4)
    run = sum(s for a, s, n in m4 if base(n) in entered)
    print("%d functions entered after the freeze (%s); in the M4 build %d of %d B of functions"
          " (%.0f %%)" % (len(entered), tag, run, total, 100.0 * run / max(total, 1)))
    files = collections.defaultdict(lambda: [0, 0])
    for a, s, n in m4:
        obj = owner.get(n, "?")
        obj = re.sub(r"^.*?build/[^/]+/", "", obj)
        files[obj][0] += s
        if base(n) in entered:
            files[obj][1] += s
    print("M4 code by object file (bytes, bytes the race entered), biggest never-entered first:")
    for obj, (s, r) in sorted(files.items(), key=lambda kv: -(kv[1][0] - kv[1][1]))[:50]:
        print("  %-60s %8d %8d" % (obj[:60], s, r))
    return 0


if __name__ == "__main__":
    sys.exit(main())
