#!/usr/bin/env python3
"""Size report for a Duke Nukem 3D DUKE3D.GRP: what would have to live in the xBuddy's
internal flash (~1919 KB for the whole application, engine code included).

    python3 tools/grp_report.py path/to/DUKE3D.GRP [--maps E1L1.MAP,E1L2.MAP]

Prints the GRP contents by type, the tile (ART) totals, and per map the tiles that the
map itself references (sector floors/ceilings, walls, masked walls, sprites, each with
its animation frames). That per-map number is a LOWER bound: actors spawned by GAME.CON
(enemies' frames, debris, weapons, HUD, menus, fonts) come on top; the real set must
come from a tile-use log of the running game.
"""
import argparse
import collections
import struct
import sys

def read_grp(path):
    data = open(path, 'rb').read()
    if data[:12] != b'KenSilverman':
        sys.exit('not a GRP file')
    n, = struct.unpack_from('<I', data, 12)
    files, off = [], 16 + 16 * n
    for i in range(n):
        name = data[16 + 16 * i:28 + 16 * i].rstrip(b'\0').decode('ascii', 'replace')
        size, = struct.unpack_from('<I', data, 28 + 16 * i)
        files.append((name, data[off:off + size]))
        off += size
    return files


def read_art(blob, tiles):
    ver, _, start, end = struct.unpack_from('<4i', blob, 0)
    cnt = end - start + 1
    sx = struct.unpack_from('<%dh' % cnt, blob, 16)
    sy = struct.unpack_from('<%dh' % cnt, blob, 16 + 2 * cnt)
    anm = struct.unpack_from('<%dI' % cnt, blob, 16 + 4 * cnt)
    for i in range(cnt):
        tiles[start + i] = (sx[i], sy[i], anm[i])


def anim_frames(tiles, pic):
    """pic plus the frames of its picanm animation (low 6 bits = frame count)."""
    t = tiles.get(pic)
    if not t:
        return {pic}
    num, typ = t[2] & 63, (t[2] >> 6) & 3
    if not num or not typ:
        return {pic}
    if typ == 3:  # backwards
        return {pic - k for k in range(num + 1)}
    return {pic + k for k in range(num + 1)}


def map_tiles(blob, tiles):
    ver, = struct.unpack_from('<i', blob, 0)
    if ver != 7:
        return None
    p = 20
    ns, = struct.unpack_from('<H', blob, p); p += 2
    used = set()
    for i in range(ns):
        s = p + 40 * i
        used.add(struct.unpack_from('<h', blob, s + 16)[0])  # ceilingpicnum
        used.add(struct.unpack_from('<h', blob, s + 26)[0])  # floorpicnum
    p += 40 * ns
    nw, = struct.unpack_from('<H', blob, p); p += 2
    for i in range(nw):
        w = p + 32 * i
        used.add(struct.unpack_from('<h', blob, w + 16)[0])  # picnum
        used.add(struct.unpack_from('<h', blob, w + 18)[0])  # overpicnum
    p += 32 * nw
    nsp, = struct.unpack_from('<H', blob, p); p += 2
    for i in range(nsp):
        used.add(struct.unpack_from('<h', blob, p + 44 * i + 14)[0])
    out = set()
    for pic in used:
        out |= anim_frames(tiles, pic)
    return out, ns, nw, nsp


def tile_bytes(tiles, pics):
    return sum(tiles[p][0] * tiles[p][1] for p in pics if p in tiles)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('grp')
    ap.add_argument('--maps', default='')
    a = ap.parse_args()
    files = read_grp(a.grp)
    by_ext = collections.Counter()
    cnt = collections.Counter()
    for name, blob in files:
        ext = name.rsplit('.', 1)[-1].upper()
        by_ext[ext] += len(blob)
        cnt[ext] += 1
    total = sum(by_ext.values())
    print('GRP %s: %d files, %.0f KB' % (a.grp, len(files), total / 1024))
    for ext, size in by_ext.most_common():
        print('  %-4s %4d files %8.0f KB' % (ext, cnt[ext], size / 1024))
    tiles = {}
    for name, blob in files:
        if name.upper().endswith('.ART'):
            read_art(blob, tiles)
    real = [p for p, t in tiles.items() if t[0] > 0 and t[1] > 0]
    print('tiles: %d with pixels, %.0f KB of pixels' % (len(real), tile_bytes(tiles, real) / 1024))
    want = {m.strip().upper() for m in a.maps.split(',') if m.strip()}
    print('per map (tiles referenced by the map itself, incl. animation frames; lower bound):')
    for name, blob in files:
        if not name.upper().endswith('.MAP') or (want and name.upper() not in want):
            continue
        r = map_tiles(blob, tiles)
        if r is None:
            print('  %-10s unsupported map version' % name)
            continue
        pics, ns, nw, nsp = r
        print('  %-10s map %4.0f KB  sectors %4d walls %5d sprites %4d  tiles %4d = %5.0f KB'
              % (name, len(blob) / 1024, ns, nw, nsp, len(pics), tile_bytes(tiles, pics) / 1024))


if __name__ == '__main__':
    main()
