#!/usr/bin/env python3
"""Compare two render_test runs (e.g. the PC and the qemu-arm build).

Usage: compare.py DIR_A DIR_B

Reads DIR/run.log ("frame SCENE N CRC" lines) and the shots DIR/SCENE-NNN.ppm of both runs.
Prints per scene how many frames have the same CRC and, for each shot both runs saved, how
many pixels differ (and the largest colour difference). Exit code 1 if any shot has more than
0.5 % differing pixels (a real difference, not float rounding at triangle edges).
"""
import re
import sys
from pathlib import Path


def crcs(d):
    out = {}
    for line in (Path(d) / 'run.log').read_text().splitlines():
        m = re.match(r'^frame (\S+) (\d+) ([0-9a-f]{8})$', line)
        if m:
            out[(m.group(1), int(m.group(2)))] = m.group(3)
    return out


def ppm(path):
    data = path.read_bytes()
    parts = data.split(b'\n', 3)
    w, h = map(int, parts[1].split())
    return w, h, parts[3][:w * h * 3]


def main():
    a, b = sys.argv[1], sys.argv[2]
    ca, cb = crcs(a), crcs(b)
    scenes = sorted({k[0] for k in ca})
    bad = False
    for s in scenes:
        frames = sorted(k[1] for k in ca if k[0] == s)
        same = sum(1 for f in frames if ca.get((s, f)) == cb.get((s, f)))
        line = '%-16s CRC same %d/%d' % (s, same, len(frames))
        for f in (frames[0], frames[-1]):
            pa, pb = Path(a) / ('%s-%03d.ppm' % (s, f)), Path(b) / ('%s-%03d.ppm' % (s, f))
            if not (pa.exists() and pb.exists()):
                continue
            wa, ha, xa = ppm(pa)
            wb, hb, xb = ppm(pb)
            if (wa, ha) != (wb, hb):
                line += '  frame %d: size differs' % f
                bad = True
                continue
            diff = 0
            worst = 0
            for i in range(0, len(xa), 3):
                if xa[i:i + 3] != xb[i:i + 3]:
                    diff += 1
                    worst = max(worst, max(abs(xa[i + k] - xb[i + k]) for k in range(3)))
            pct = 100.0 * diff / (wa * ha)
            line += '  frame %d: %d px differ (%.2f %%, max %d)' % (f, diff, pct, worst)
            if pct > 0.5:
                bad = True
        print(line)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
