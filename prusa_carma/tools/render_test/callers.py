#!/usr/bin/env python3
"""Which functions call the software double helpers most (m4-render-test).

Usage: callers.py RUN_LOG ELF ADDR2LINE [frames]

Reads the "dcaller ADDR COUNT" lines of tools/render_test/m4_linux.c, names each return
address with addr2line, adds them up per function and prints the top ones with their
calls per frame (frames = all scenes' frames together, default 56).
"""
import collections
import re
import subprocess
import sys


def main():
    log, elf, addr2line = sys.argv[1], sys.argv[2], sys.argv[3]
    frames = int(sys.argv[4]) if len(sys.argv) > 4 else 56
    rows = []
    for line in open(log):
        m = re.match(r'^dcaller 0x([0-9a-f]+) (\d+)$', line.strip())
        if m:
            rows.append((int(m.group(1), 16), int(m.group(2))))
    if not rows:
        print('callers: no dcaller lines')
        return
    out = subprocess.run([addr2line, '-f', '-e', elf] + ['0x%x' % (a - 1) for a, _ in rows],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    per_fn = collections.Counter()
    where = {}
    for i, (addr, n) in enumerate(rows):
        fn = out[2 * i]
        loc = out[2 * i + 1].split('/engine/')[-1].split('/tools/')[-1]
        per_fn[fn] += n
        where.setdefault(fn, loc.split(':')[0])
    total = sum(per_fn.values())
    print('double helper calls by caller (all call sites, all scenes): %d per frame' % (total // frames))
    for fn, n in per_fn.most_common(25):
        print('  %7d per frame  %5.1f %%  %s (%s)' % (n // frames, 100.0 * n / total, fn, where[fn]))


if __name__ == '__main__':
    main()
