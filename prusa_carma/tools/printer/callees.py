#!/usr/bin/env python3
"""The functions a race could call beyond those the PC test's drives entered (make printer-elf).

  python3 tools/printer/callees.py ELF NAMES.TXT NOT.TXT > ALL.TXT

ELF: the printer's program with every function in it (build/printer/sizes/carma.elf). NAMES.TXT: the
functions the drives entered. Prints them and everything they call, directly, at any depth: a checkpoint, a
wreck or a power-up no drive met still has its code on the printer. NOT.TXT: patterns (regular
expressions, whole names) of what stays out with all that only it calls: network play, sound, action
replays, menus, loading, the PC's 2D screens. Calls through pointers are not seen (the drives' lists
have those they met). The sizes go to stderr.
"""
import collections
import re
import subprocess
import sys

BUILDER = {"DoGame", "DoProgram", "GameMain", "original_main", "main", "carma_builder_c", "carma_builder_start"}


def run(*args):
    return subprocess.run(args, capture_output=True, text=True, check=True).stdout


def plain(name):
    """without the suffixes of GCC's clones (.isra.0, .part.0, ...), as racecode.py's patterns"""
    return name.split(".")[0]


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    names = {n.split("#")[0].strip() for n in open(sys.argv[2])} - {""}
    lines = (n.split("#")[0].strip() for n in open(sys.argv[3]))
    out = re.compile("|".join("(?:%s)" % n for n in lines if n) or "(?!)")
    calls = collections.defaultdict(set)
    current = None
    for line in run("arm-none-eabi-objdump", "-d", "--no-show-raw-insn", sys.argv[1]).splitlines():
        m = re.match(r"[0-9a-f]+ <(.+)>:", line)
        if m:
            current = plain(m.group(1))
            continue
        m = re.search(r"\tb[a-z]*(?:\.[nw])?\t[0-9a-f]+ <([^>+]+)>", line)
        if m and plain(m.group(1)) != current:
            calls[current].add(plain(m.group(1)))
    size = collections.Counter()
    for line in run("arm-none-eabi-nm", "-S", sys.argv[1]).splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "tT":
            size[plain(p[3])] += int(p[1], 16)
    # the engine's functions have sections of their own; the C library is libreach.py's
    game = {plain(n) for n in re.findall(r"\s\.text\.([\w.]+)", open(sys.argv[1][:-4] + ".map").read())}
    todo = [n for n in names if n not in BUILDER]
    found = set(names)
    while todo:
        for n in calls[todo.pop()]:
            if n not in found and n in game and not out.fullmatch(n):
                found.add(n)
                todo.append(n)
    new = found - names
    print("\n".join(sorted(found)))
    print("%d functions entered (%d B), %d more they could call (%d B)" % (
        len(names), sum(size[n] for n in names), len(new), sum(size[n] for n in new)), file=sys.stderr)
    for n in sorted(new, key=lambda n: -size[n]):
        print("  %6d %s" % (size[n], n), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
