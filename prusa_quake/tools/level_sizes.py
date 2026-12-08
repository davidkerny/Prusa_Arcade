#!/usr/bin/env python3
"""Per-level data budget from a PC test log (build/host/run.log of qhost).

  python3 tools/level_sizes.py build/host/run.log build/pak0conv.pak

For each level: the engine's own internal-flash data (its "Caching to flash" lines; the skin
cache of CL_ParseServerInfo listed apart, it is optional), the pak files the level opened, the
BSP split into lumps that are only read while loading and lumps read while playing
(textures, lighting), and the sum that has to stay readable during play.
"""
import re
import struct
import sys
from collections import defaultdict

LUMPS = ['entities', 'planes', 'textures', 'vertexes', 'visibility', 'nodes', 'texinfo', 'faces',
         'lighting', 'clipnodes', 'leafs', 'marksurf', 'edges', 'surfedges', 'models']
PLAY_LUMPS = ('textures', 'lighting')   # read by the renderer during play


def pak_dir(path):
    d = open(path, 'rb').read()
    _, off, ln = struct.unpack('<4sii', d[:12])
    files = {}
    for i in range(ln // 64):
        n, o, s = struct.unpack('<56sii', d[off + i * 64:off + i * 64 + 64])
        files[n.split(b'\0')[0].decode()] = (o, s)
    return d, files


def bsp_lumps(d, o):
    return {LUMPS[i]: struct.unpack('<ii', d[o + 4 + 8 * i:o + 12 + 8 * i])[1] for i in range(15)}


def main(log, pak):
    d, files = pak_dir(pak)
    level = 'boot'
    engine = defaultdict(lambda: defaultdict(int))
    opened = defaultdict(set)
    for line in open(log, errors='replace'):
        if line.startswith('level_reset '):
            level = line.split()[1]
        elif line.startswith('file '):
            p = line.split()
            opened[p[1]].add(p[2])
        elif 'Caching to flash' in line:
            r = int(re.search(r'requested (\d+)', line).group(1))
            f = re.search(r'function (\w+)', line).group(1)
            engine[level][f] += r
    K = 1024
    print(f"{'level':8} {'engine':>7} {'skins':>6} {'bsp play':>8} {'tex':>5} {'light':>5} "
          f"{'models':>7} {'other':>6} {'total':>6}  (KB; total = engine + bsp play + models + other)")
    for lv in opened:
        if lv in ('boot', 'demo'):
            continue
        e = sum(v for k, v in engine[lv].items() if k != 'CL_ParseServerInfo')
        sk = engine[lv].get('CL_ParseServerInfo', 0)
        bspplay = tex = light = models = other = 0
        for name in opened[lv]:
            o, s = files[name]
            if name.endswith('.bsp') and name.startswith('maps/') and not name.startswith('maps/b_'):
                L = bsp_lumps(d, o)
                tex, light = L['textures'], L['lighting']
                bspplay += tex + light
            elif name.endswith(('.mdl', '.spr')) or name.startswith('maps/b_'):
                models += s
            elif name.startswith('demo'):
                continue
            else:
                other += s
        tot = e + bspplay + models + other
        print(f"{lv:8} {e//K:7} {sk//K:6} {bspplay//K:8} {tex//K:5} {light//K:5} {models//K:7} {other//K:6} {tot//K:6}")


if __name__ == '__main__':
    main(*sys.argv[1:3])
