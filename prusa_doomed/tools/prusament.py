#!/usr/bin/env python3
"""Add the Prusament spool, prusa_doomed's easter egg item, to the WAD.

Once the game has been finished, the first map starts again with a big spool in front of
the player; picking it up gives IDDQD + IDKFA (engine/source/p_prusament.c). This draws its
8 sprite frames, PSPLA0..PSPLH0: a black spool with Prusa orange filament showing through
the hexagonal holes of its flanges, the honeycomb that makes a Prusament spool recognizable,
turning about its vertical axis. 8 frames make half a turn: the spool looks the same after
180 degrees. The game shows them fullbright, 4 tics each.

Run it on the output of tools/prusa_face.py (or tools/strip_wad.py), before tools/gba_wad.py:
  python3 tools/prusament.py in.wad out.wad [--preview spool.png]

The picture is this repository's own: the small ray tracer below draws a model of the spool,
the colours are the nearest ones in the WAD's PLAYPAL. The frames go in before S_END.
A fan homage, not affiliated with or endorsed by Prusa Research.
"""
import argparse
import math
import struct
import sys

from prusa_face import read_wad, write_png, write_wad

FRAMES = 8
SCALE = 0.25                    # pixels per mm: the 200 mm spool is 50 px tall
ELEVATION = math.radians(12)    # seen a little from above, like an item on the floor
SS = 4                          # samples per pixel and axis
CANVAS = 64                     # square canvas around the spool's centre, cropped afterwards

# The spool in mm, its axle along x.
R_FLANGE = 100.0
T_FLANGE = 3.5
HALF_W = 36.0                   # outer faces of the flanges at x = -HALF_W and +HALF_W
R_HOLE = 27.0                   # the hub hole
R_COIL = 92.0                   # filament wound up to here
# The flanges' honeycomb: hexagonal holes between a solid ring around the hub and a solid
# rim, cut off where they reach either (like honeycomb infill inside its perimeters).
HEX_IN, HEX_OUT = 40.0, 89.0
HEX_PITCH = 20.0                # centre to centre
HEX_WALL = 4.0

PLASTIC = (38, 38, 42)
BARREL = (26, 26, 29)
ORANGE = (250, 104, 49)         # Prusa orange, #FA6831

LIGHT = (-0.45, 0.75, 0.55)     # from the upper left, in front


def norm(v):
    n = math.sqrt(sum(c * c for c in v))
    return tuple(c / n for c in v)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


# --- the model ---------------------------------------------------------------------------

def shell_hit(o, d, ri, ro, x0, x1, windowed):
    """First entry of the ray o + t d into {ri <= r <= ro, x0 <= x <= x1}, r = distance
    from the x axis, minus the honeycomb's holes if windowed: (t, part) with part outer /
    inner / cap0 (x = x0) / cap1, or None."""
    best = None
    a = d[1] * d[1] + d[2] * d[2]
    b = 2 * (o[1] * d[1] + o[2] * d[2])
    c = o[1] * o[1] + o[2] * o[2]
    if a > 1e-12:
        disc = b * b - 4 * a * (c - ro * ro)
        if disc >= 0:
            t = (-b - math.sqrt(disc)) / (2 * a)          # entering the outer cylinder
            if t > 0 and x0 <= o[0] + t * d[0] <= x1:
                best = (t, "outer")
        disc = b * b - 4 * a * (c - ri * ri)
        if disc >= 0:
            t = (-b + math.sqrt(disc)) / (2 * a)          # leaving the hole
            if t > 0 and x0 <= o[0] + t * d[0] <= x1 and (best is None or t < best[0]):
                best = (t, "inner")
    if abs(d[0]) > 1e-12:
        for xc, part in ((x0, "cap0"), (x1, "cap1")):
            t = (xc - o[0]) / d[0]
            if t <= 0 or (best is not None and t >= best[0]):
                continue
            y, z = o[1] + t * d[1], o[2] + t * d[2]
            if ri * ri <= y * y + z * z <= ro * ro and not (windowed and in_hole(y, z, xc)):
                best = (t, part)
    return best


def face_s(z, x):
    """Horizontal coordinate on a flange face as seen from outside that flange, so that both
    flanges look the same and the spool the same after half a turn."""
    return z if x < 0 else -z


HEX_ROW = HEX_PITCH * math.sqrt(3) / 2
HEX_DIRS = [(1.0, 0.0), (0.5, math.sqrt(3) / 2), (-0.5, math.sqrt(3) / 2)]


def in_hole(y, z, x):
    """In one of the hexagonal holes of the flange at x? Both flanges have the same
    honeycomb as seen from outside, centred on the axle."""
    if not HEX_IN ** 2 <= y * y + z * z <= HEX_OUT ** 2:
        return False
    s = face_s(z, x)
    j0 = round(y / HEX_ROW)
    best = None
    for j in (j0 - 1, j0, j0 + 1):
        i0 = round(s / HEX_PITCH - j / 2)
        for i in (i0 - 1, i0, i0 + 1):
            cs, cy = HEX_PITCH * (i + j / 2), HEX_ROW * j
            dist = (s - cs) ** 2 + (y - cy) ** 2
            if best is None or dist < best[0]:
                best = (dist, s - cs, y - cy)
    _, ds, dy = best
    inner = (HEX_PITCH - HEX_WALL) / 2   # the hole's flat-to-flat half width
    return all(abs(ds * ux + dy * uy) <= inner for ux, uy in HEX_DIRS)


SHELLS = [  # inner and outer radius, x range, windows
    (R_HOLE, R_FLANGE, -HALF_W, -HALF_W + T_FLANGE, True),        # left flange
    (R_HOLE, R_FLANGE, HALF_W - T_FLANGE, HALF_W, True),          # right flange
    (R_HOLE, R_COIL, -HALF_W + T_FLANGE, HALF_W - T_FLANGE, False),  # filament on the barrel
]


def shade(o, d, light, view):
    """Colour seen along the ray (spool coordinates), or None for nothing hit."""
    best = None
    for k, shell in enumerate(SHELLS):
        h = shell_hit(o, d, *shell)
        if h and (best is None or h[0] < best[0]):
            best = (h[0], h[1], k)
    if best is None:
        return None
    t, part, k = best
    p = (o[0] + t * d[0], o[1] + t * d[1], o[2] + t * d[2])
    r = math.hypot(p[1], p[2]) or 1.0
    if part == "outer":
        n = (0.0, p[1] / r, p[2] / r)
    elif part == "inner":
        n = (0.0, -p[1] / r, -p[2] / r)
    else:
        n = (-1.0, 0.0, 0.0) if part == "cap0" else (1.0, 0.0, 0.0)

    coil = k == 2
    shine, power, ambient = 0.35, 24, 0.32
    if part == "inner":
        base = BARREL
    elif coil:
        # the filament glows a little; faint windings around the axle, or rings on its side
        f = 0.95 + 0.05 * math.cos((p[0] if part == "outer" else r) * 2 * math.pi / 6.0)
        base = tuple(c * f for c in ORANGE)
        shine, power, ambient = 0.2, 16, 0.55
    else:
        base = PLASTIC

    diffuse = max(0.0, dot(n, light))
    half = norm((light[0] + view[0], light[1] + view[1], light[2] + view[2]))
    spec = shine * max(0.0, dot(n, half)) ** power
    rgb = tuple(min(255.0, c * (ambient + 0.8 * diffuse) + 255 * spec) for c in base)
    return rgb, base is not PLASTIC and base[0] > 1.5 * base[2]  # orange: the ramp


def render(theta):
    """One frame: the canvas as rows of (r, g, b) or None, the spool's centre in the middle."""
    ce, se = math.cos(ELEVATION), math.sin(ELEVATION)
    d_w = (0.0, -se, -ce)           # looking forward and a little down
    up_w = (0.0, ce, -se)
    ct, st = math.cos(theta), math.sin(theta)

    def local(v):                   # world -> spool: turn by -theta about the vertical axis
        return (ct * v[0] - st * v[2], v[1], st * v[0] + ct * v[2])

    d = local(d_w)
    light = local(norm(LIGHT))
    view = local((0.0, se, ce))
    rows = []
    for j in range(CANVAS):
        row = []
        for i in range(CANVAS):
            acc, hits, orange = [0.0, 0.0, 0.0], 0, 0
            for sj in range(SS):
                v = (CANVAS / 2 - (j + (sj + 0.5) / SS)) / SCALE
                for si in range(SS):
                    u = (i + (si + 0.5) / SS - CANVAS / 2) / SCALE
                    o_w = (u, v * up_w[1] - 500 * d_w[1], v * up_w[2] - 500 * d_w[2])
                    hit = shade(local(o_w), d, light, view)
                    if hit:
                        c, is_orange = hit
                        hits += 1
                        orange += is_orange
                        acc[0] += c[0]
                        acc[1] += c[1]
                        acc[2] += c[2]
            if hits * 2 >= SS * SS:
                row.append((tuple(a / hits for a in acc), orange * 2 >= hits))
            else:
                row.append(None)
        rows.append(row)
    return rows


# --- palette and patches -----------------------------------------------------------------

# Doom's orange ramp, light to dark: orange pixels are mapped by brightness onto it, so that
# the shading stays orange instead of drifting to pink or brown.
ORANGE_RAMP = [211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223, 232, 233, 234, 235]


def luma(c):
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


def nearest(playpal):
    pal = [tuple(playpal[3 * i:3 * i + 3]) for i in range(256)]
    cache = {}

    def find(cell):
        rgb, is_orange = cell
        if is_orange:
            return min(ORANGE_RAMP, key=lambda i: abs(luma(pal[i]) - luma(rgb)))
        key = tuple(int(c) for c in rgb)
        if key not in cache:
            r, g, b = key
            best, best_d = 0, None
            for i, (pr, pg, pb) in enumerate(pal):
                m = (r + pr) / 2
                dist = (2 + m / 256) * (r - pr) ** 2 + 4 * (g - pg) ** 2 + (2 + (255 - m) / 256) * (b - pb) ** 2
                if best_d is None or dist < best_d:
                    best, best_d = i, dist
            cache[key] = best
        return cache[key]
    return find


def make_patch(rows, find):
    """Crop to the drawn pixels and encode a Doom picture; offsets put the spool's centre
    over the thing's position and its lowest point (under the centre) on the floor."""
    cells = [(i, j) for j, row in enumerate(rows) for i, c in enumerate(row) if c is not None]
    x0, x1 = min(i for i, _ in cells), max(i for i, _ in cells)
    y0, y1 = min(j for _, j in cells), max(j for _, j in cells)
    w, h = x1 - x0 + 1, y1 - y0 + 1
    floor_row = CANVAS / 2 + R_FLANGE * math.cos(ELEVATION) * SCALE
    left, top = CANVAS // 2 - x0, round(floor_row) - y0
    columns = []
    for x in range(x0, x1 + 1):
        col, y = bytearray(), y0
        while y <= y1:
            if rows[y][x] is None:
                y += 1
                continue
            start, run = y, []
            while y <= y1 and rows[y][x] is not None:
                run.append(find(rows[y][x]))
                y += 1
            col += bytes([start - y0, len(run), run[0]]) + bytes(run) + bytes([run[-1]])
        columns.append(bytes(col) + b"\xff")
    offsets, body = [], bytearray()
    for col in columns:
        offsets.append(8 + 4 * w + len(body))
        body += col
    return struct.pack("<hhhh", w, h, left, top) + struct.pack(f"<{w}I", *offsets) + bytes(body)


def patch_pixels(patch):
    w, h, left, top = struct.unpack_from("<hhhh", patch, 0)
    out = [[None] * w for _ in range(h)]
    for x in range(w):
        p = struct.unpack_from("<I", patch, 8 + 4 * x)[0]
        while patch[p] != 0xFF:
            row, length = patch[p], patch[p + 1]
            for k in range(length):
                out[row + k][x] = patch[p + 3 + k]
            p += length + 4
    return w, h, left, top, out


def preview(path, patches, playpal, scale=4):
    """The frames side by side, the floor line under each."""
    cell = CANVAS * scale
    w, h = cell * len(patches), cell
    rgb = bytearray(bytes((48, 44, 40)) * (w * h))
    for n, patch in enumerate(patches):
        pw, ph, left, top, px = patch_pixels(patch)
        ox, oy = n * cell + cell // 2 - left * scale, cell * 3 // 4 - top * scale
        for y in range(cell * 3 // 4, cell * 3 // 4 + 2):
            for x in range(n * cell + 8, (n + 1) * cell - 8):
                rgb[3 * (y * w + x):3 * (y * w + x) + 3] = bytes((90, 84, 76))
        for y in range(ph):
            for x in range(pw):
                c = px[y][x]
                if c is None:
                    continue
                col = playpal[3 * c:3 * c + 3]
                for yy in range(scale):
                    for xx in range(scale):
                        X, Y = ox + x * scale + xx, oy + y * scale + yy
                        if 0 <= X < w and 0 <= Y < h:
                            rgb[3 * (Y * w + X):3 * (Y * w + X) + 3] = col
    write_png(path, w, h, rgb)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inwad")
    ap.add_argument("outwad")
    ap.add_argument("--preview", metavar="PNG", help="also write the frames as a picture")
    args = ap.parse_args()

    ident, lumps = read_wad(args.inwad)
    names = [name for name, _ in lumps]
    if "PLAYPAL" not in names:
        sys.exit("prusament: no PLAYPAL in the WAD")
    if any(name.startswith("PSPL") for name in names):
        sys.exit("prusament: the WAD has PSPL lumps already")
    ends = [i for i, name in enumerate(names) if name in ("S_END", "SS_END")]
    if not ends:
        sys.exit("prusament: no S_END in the WAD")
    playpal = lumps[names.index("PLAYPAL")][1]
    find = nearest(playpal)

    patches = [make_patch(render(math.pi * k / FRAMES), find) for k in range(FRAMES)]
    frames = [[f"PSPL{chr(ord('A') + k)}0", patch] for k, patch in enumerate(patches)]
    lumps[ends[-1]:ends[-1]] = frames
    write_wad(args.outwad, ident, lumps)
    sizes = [len(p) for p in patches]
    print(f"prusament: {FRAMES} spool frames, {sum(sizes)} bytes "
          f"({min(sizes)}-{max(sizes)} each, up to {max(struct.unpack_from('<h', p, 2)[0] for p in patches)} px tall)")
    if args.preview:
        preview(args.preview, patches, playpal)
        print(f"prusament: wrote {args.preview}")


if __name__ == "__main__":
    main()
