#!/usr/bin/env python3
"""Give the status bar face Josef Prusa's look: grey cap, thick black glasses and a short,
trimmed beard, somewhere between his well-known cartoon avatar and the original Doom
marine. A fan homage, not affiliated with or endorsed by Prusa Research or
Josef Prusa.

Run it on the output of tools/strip_wad.py, before tools/gba_wad.py:
  python3 tools/prusa_face.py doom-strip.wad doom-face.wad [--preview faces.png]

It only changes colours of the 42 STF* face patches (5 pain levels x straight, turned
left/right, ouch, evil grin, rampage, plus god mode and dead). Every patch keeps its size,
offsets, transparent pixels and byte layout, the palette stays Doom's, the shading comes
from the original pixels and the engine animates the faces exactly as before:
  - hair -> grey cap, short dark hair below it,
  - glasses with thick black rims, white glass and pupils that follow the look,
  - trimmed beard: a dark line along the jaw, mustache, small chin patch, light stubble
    on the chin; the cheeks stay bare,
  - blood, teeth and open mouths are never repainted.

The overlays below are this repository's own drawing: masks on a grid in screen
coordinates (x = patch x - left offset, y = patch y - top offset); no id Software pixels
are stored here. They fit the faces of DOOM 1.9 (the shareware doom1.wad has them). If the
faces in your WAD are different, nothing is changed and a warning says so. In the Makefile,
FACE=doomguy skips this step.
"""
import argparse
import hashlib
import struct
import sys
import zlib
from pathlib import Path

CW, CH = 36, 34  # overlay grid, big enough for every face

# Mask letters:
#   C cap (grey, shaded by the hair's brightness)    K cap edge (darker grey)
#   H short hair under the cap (near black)           G glasses rim (black)
#   L glass: white with the eye drawn on it (EYES below), pink from pain level 2, blood kept
#   W eyebrow (dark)
#   B beard (dark brown): sideburns, mustache, chin patch
#   j jaw: beard within 2 px of the face's edge (side or bottom), stubble on the 3rd, then skin
#   c chin: like j, but stubble instead of skin further in
#   s stubble (about every other pixel a little darker)
#   M keep (lips drawn in skin colours)
# Only skin and hair pixels (palette 50-79, Doom's flesh-to-brown ramp) are repainted, except
# G (always black), the eyes behind L and the closed mouth line (palette 160-167) in the beard.
CAP = list(range(98, 110))        # greys, light to dark
EDGE = list(range(105, 111))
HAIR = [239, 1, 2]                # near-black browns
BEARD = [72, 73, 74, 75, 76, 77, 238, 239, 1, 2]
GLASS = [80, 80, 82]              # lens rows, top to bottom: white, light grey at the bottom
PINK = [16, 17, 18]               # bloodshot
GOLD = [229, 231, 162]            # god mode
MOUTH = 68                        # closed mouth: a darker skin line instead of the orange one
SKIN = range(50, 80)
LIPS = range(160, 168)


# --- overlays ---------------------------------------------------------------------------

def blank():
    return [[" "] * CW for _ in range(CH)]


def put(t, x, y, k):
    if 0 <= x < CW and 0 <= y < CH:
        t[y][x] = k


def lens(t, x0, y0, x1, y1):
    """Glasses: black rim, white glass inside (the eye drawn on it)."""
    for x in range(x0, x1 + 1):
        put(t, x, y0, "G")
        put(t, x, y1, "G")
    for y in range(y0, y1 + 1):
        put(t, x0, y, "G")
        put(t, x1, y, "G")
    for y in range(y0 + 1, y1):
        for x in range(x0 + 1, x1):
            put(t, x, y, "L")


def frontal(E, M, HL, keep=(), tilt=0, brows=True, stache=None, patch=None):
    """Faces looking ahead (head x 5..28, symmetric around x = 16.5).

    E: eye row, M: mouth row, HL: lowest hair row, keep: lip pixels to leave alone,
    tilt: rows the right lens hangs lower (the dead face's knocked glasses),
    brows: dark eyebrows on the row above the glasses,
    stache: mustache (row, x0, x1), its ends one row lower too; default the row above the
    mouth, x 13-20; patch: chin patch (x0, x1, y0, y1), default x 16-17 below the lower lip."""
    srow, sx0, sx1 = stache or (M - 1, 13, 20)
    px0, px1, py0, py1 = patch or (16, 17, M + 2, M + 3)
    t = blank()
    for y in range(0, HL - 1):
        for x in range(CW):
            put(t, x, y, "C")
    for y in (HL - 1, HL):
        for x in range(CW):
            put(t, x, y, "K")
    for y in range(HL + 1, E - 2):
        for x in list(range(0, 9)) + list(range(25, CW)):
            put(t, x, y, "H")
    # trimmed beard: sideburns down to a line along the jaw, mustache, chin patch
    for y in range(E + 4, CH):
        for x in range(CW):
            mx = x if x <= 16 else 33 - x
            if mx <= 8 or y >= srow - 1:
                put(t, x, y, "c" if 13 <= x <= 20 and y >= py0 else "j")
    for x in (7, 8, 25, 26):
        for y in range(E, E + 4):
            put(t, x, y, "B")
    for x in range(sx0, sx1 + 1):
        put(t, x, srow, "B")
    for x in (sx0, sx1):
        put(t, x, srow + 1, "B")
    for y in range(py0, py1 + 1):
        for x in range(px0, px1 + 1):
            put(t, x, y, "B")
    # glasses: lenses x 9..15 and 18..24, bridge, temples to the ears
    lens(t, 9, E - 2, 15, E + 2)
    lens(t, 18, E - 2 + tilt, 24, E + 2 + tilt)
    for x in (7, 8, 16, 17):
        put(t, x, E - 1, "G")
    for x in (25, 26):
        put(t, x, E - 1 + tilt, "G")
    if brows:
        for x in list(range(10, 15)) + list(range(19, 24)):
            put(t, x, E - 4, "W")
    for x, y in keep:
        put(t, x, y, "M")
    return t


def turned(cap, hair, sideburn, jaw, stache, patch, chin, lenses, rims, brows):
    """Faces turned to the right (the left turns are these mirrored).

    cap: (x0, x1, row of the band) runs; hair, sideburn: rectangles (y0, y1, x0, x1);
    jaw: per row (y, x0, x1) of the jaw line's area, every row below the last one whole;
    stache: mustache runs (y, x0, x1); patch: chin patch (x0, x1, y0, y1);
    chin: stubble (x0, x1, from row); lenses: rectangles (x0, y0, x1, y1);
    rims: bridge and temple (y, x0, x1); brows: (y, x0, x1)."""
    t = blank()
    for x0, x1, top in cap:
        for x in range(x0, x1 + 1):
            for y in range(0, top):
                put(t, x, y, "C")
            put(t, x, top, "K")
            put(t, x, top + 1, "K")
    for y, x0, x1 in jaw:
        for x in range(x0, x1 + 1):
            put(t, x, y, "j")
    for y in range(jaw[-1][0] + 1, CH):
        for x in range(5, CW):
            put(t, x, y, "j")
    x0, x1, y0 = chin
    for y in range(y0, CH):
        for x in range(x0, x1 + 1):
            put(t, x, y, "c")
    for y0, y1, x0, x1 in hair:
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                put(t, x, y, "H")
    y0, y1, x0, x1 = sideburn
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            put(t, x, y, "B")
    for y, x0, x1 in stache:
        for x in range(x0, x1 + 1):
            put(t, x, y, "B")
    x0, x1, y0, y1 = patch
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            put(t, x, y, "B")
    for x0, y0, x1, y1 in lenses:
        lens(t, x0, y0, x1, y1)
    for y, x0, x1 in rims:
        for x in range(x0, x1 + 1):
            put(t, x, y, "G")
    for y, x0, x1 in brows:
        for x in range(x0, x1 + 1):
            put(t, x, y, "W")
    return t


def mouth_line(row, x0, x1):
    return [(x, row) for x in range(x0, x1 + 1)]


OVERLAYS = {
    # eyes on row 16, closed mouth on row 25: pain levels 0-1, god mode
    "ST01": frontal(E=16, M=25, HL=9),
    # eyes wide open, mouth open on rows 25-29 (the chin patch goes under it)
    "OUCH": frontal(E=16, M=25, HL=9, patch=(16, 17, 30, 30)),
    # eyes on row 18: pain levels 2-4 (messier hair, lower brows), evil grin, rampage
    "ST2": frontal(E=18, M=25, HL=11, keep=mouth_line(25, 14, 19) + [(15, 26)],
                   patch=(16, 17, 28, 29)),
    "ST34": frontal(E=18, M=24, HL=12, keep=mouth_line(24, 15, 18), patch=(16, 17, 28, 29)),
    "EVL": frontal(E=18, M=23, HL=11, stache=(23, 12, 21), patch=(16, 17, 28, 29)),
    "KILL": frontal(E=18, M=25, HL=11, stache=(24, 12, 21), patch=(16, 17, 28, 29)),
    "DEAD": frontal(E=15, M=24, HL=11, keep=mouth_line(24, 15, 18), tilt=1, brows=False),
    # turned right, pain levels 0-1: near eye (17, x 16-18), far eye (16, x 25-26),
    # teeth on rows 25-26 (x 18-24)
    "TR01": turned(
        cap=[(0, 4, 13), (5, 8, 12), (9, 10, 11), (11, 12, 10), (13, 35, 9)],
        hair=[(14, 23, 0, 5), (12, 15, 6, 9)],
        sideburn=(16, 23, 10, 11),
        jaw=[(22, 6, 17), (23, 6, 17), (24, 6, 17), (25, 6, 17), (26, 6, 17)],
        stache=[(24, 19, 25), (25, 18, 18), (25, 25, 25), (26, 25, 25)],
        patch=(21, 22, 28, 29),
        chin=(19, 25, 28),
        lenses=[(14, 15, 20, 19), (22, 14, 26, 18)],
        rims=[(15, 21, 21), (16, 10, 13)],
        brows=[(14, 15, 19), (13, 23, 25)]),
    # turned right, pain level 2: near eye (17, x 18-21), far eye (16-17, x 25-27),
    # teeth on rows 24-25 (x 18-23)
    "TR2": turned(
        cap=[(0, 5, 13), (6, 10, 12), (11, 13, 11), (14, 35, 10)],
        hair=[(14, 23, 0, 7), (13, 16, 8, 11)],
        sideburn=(17, 22, 12, 13),
        jaw=[(22, 6, 17), (23, 6, 17), (24, 6, 17), (25, 6, 17)],
        stache=[(23, 19, 25), (24, 24, 24), (25, 24, 24)],
        patch=(21, 22, 27, 28),
        chin=(18, 24, 27),
        lenses=[(17, 15, 22, 19), (24, 14, 28, 18)],
        rims=[(15, 23, 23), (16, 13, 16)],
        brows=[(14, 18, 21), (13, 25, 27)]),
    # turned right, pain levels 3-4: eyes on row 18 (x 18-21 and 24-26), bloody mouth on
    # rows 25-31 (x 20-24)
    "TR34": turned(
        cap=[(0, 4, 14), (5, 7, 13), (8, 12, 12), (13, 35, 11)],
        hair=[(15, 24, 0, 6), (14, 17, 7, 10)],
        sideburn=(18, 23, 11, 12),
        jaw=[(23, 6, 18), (24, 6, 18), (25, 6, 18)],
        stache=[(24, 19, 25), (25, 19, 19), (25, 25, 25)],
        patch=(20, 21, 29, 30),
        chin=(18, 23, 28),
        lenses=[(16, 16, 21, 20), (23, 16, 27, 20)],
        rims=[(17, 22, 22), (17, 12, 15)],
        brows=[(15, 17, 20), (15, 24, 26)]),
}

# lump -> (overlay, mirrored, dx, dy). Mirroring is x -> 33 - x (the turned faces' axis).
FRAMES = {}
for _i in range(5):
    _st, _tr = ("ST01", "TR01") if _i < 2 else ("ST2", "TR2") if _i == 2 else ("ST34", "TR34")
    for _j in range(3):
        FRAMES[f"STFST{_i}{_j}"] = (_st, False, 0, 0)
    FRAMES[f"STFTR{_i}0"] = (_tr, False, 0, 0)
    FRAMES[f"STFOUCH{_i}"] = ("OUCH", False, 0, 0)
    FRAMES[f"STFEVL{_i}"] = ("EVL", False, 0, 0)
    FRAMES[f"STFKILL{_i}"] = ("KILL", False, 0, 0)
FRAMES.update({
    "STFTL00": ("TR01", True, 0, -1),   # one row higher than the right turn
    "STFTL10": ("TR01", True, 0, 0),
    "STFTL20": ("TR2", True, 1, 0),     # one pixel further right
    "STFTL30": ("TR34", True, 0, 0),
    "STFTL40": ("TR34", True, 0, 0),
    "STFGOD0": ("ST01", False, 0, 0),
    "STFDEAD0": ("DEAD", False, 0, 0),
})

# Eyes drawn on the glass: lump -> (gaze: -1 left, 0 ahead, 1 right, style), as the
# original faces look: around, at the attacker (turned), ouch (wide), rampage (angry).
EYES = {}
for _i in range(5):
    EYES.update({f"STFST{_i}0": (1, "open"), f"STFST{_i}1": (0, "open"), f"STFST{_i}2": (-1, "open"),
                 f"STFTR{_i}0": (1, "open"), f"STFTL{_i}0": (-1, "open"), f"STFOUCH{_i}": (0, "wide"),
                 f"STFEVL{_i}": (0, "open"), f"STFKILL{_i}": (0, "angry")})
EYES.update({"STFGOD0": (0, "gold"), "STFDEAD0": (0, "closed")})

# SHA-256 of the 42 faces of DOOM 1.9 (name, size and bytes of each, in name order).
KNOWN_FACES = "11c04ca65fb1da59a4ff79fe91c4e551da04249913f7315d69ad6146012d8411"


def placed(name):
    over, mirrored, dx, dy = FRAMES[name]
    t = blank()
    for y, row in enumerate(OVERLAYS[over]):
        for x, k in enumerate(row):
            if k != " ":
                put(t, (33 - x if mirrored else x) + dx, y + dy, k)
    return t


# --- repainting -------------------------------------------------------------------------

def noise(x, y):
    """Fixed pseudo-random texture for beard and stubble (same in every frame)."""
    h = ((x * 73856093) ^ (y * 19349663)) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return (h >> 7) & 3


def pick(ramp, c, lo, hi, shift=0):
    i = (c - lo) * len(ramp) // (hi - lo + 1) + shift
    return ramp[max(0, min(len(ramp) - 1, i))]


def side_dist(can, x, y):
    """1 for a pixel on the face's left or right edge, 2 for the next one in, ..."""
    d = 1
    while (x - d >= 0 and can[y][x - d] is not None and
           x + d < CW and can[y][x + d] is not None):
        d += 1
    return d


def down_dist(can, x, y):
    """1 for a pixel on the face's bottom edge, 2 for the one above it, ..."""
    d = 1
    while y + d < CH and can[y + d][x] is not None:
        d += 1
    return d


def repaint(can, x, y, kind):
    c = can[y][x]
    n = noise(x, y)
    jitter = 1 if n == 0 else -1 if n == 1 else 0
    if kind == "G":
        return 0
    if kind in "jc":
        d = min(side_dist(can, x, y), down_dist(can, x, y))
        kind = "B" if d <= 2 else "s" if d == 3 or kind == "c" else "j"
    if kind in "Bsj" and c in LIPS:
        return MOUTH
    if c not in SKIN:
        return c
    if kind == "B":
        return pick(BEARD, c, 52, 79, jitter + 2)
    if kind == "s":
        return pick(BEARD, c, 52, 79, jitter - 1) if n < 2 else c
    if kind == "W":
        return pick(BEARD[5:], c, 50, 79)
    if kind == "H":
        return pick(HAIR, c, 60, 79)
    if kind == "C":
        return pick(CAP, c, 58, 79)
    if kind == "K":
        return pick(EDGE, c, 58, 79)
    return c


def is_blood(c):
    return 32 <= c <= 47 or 168 <= c <= 191


def lens_boxes(mask):
    """Inside of each lens as (x0, y0, x1, y1), left to right."""
    boxes, seen = [], set()
    for y in range(CH):
        for x in range(CW):
            if mask[y][x] != "L" or (x, y) in seen:
                continue
            todo, cells = [(x, y)], []
            seen.add((x, y))
            while todo:
                cx, cy = todo.pop()
                cells.append((cx, cy))
                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                    if 0 <= nx < CW and 0 <= ny < CH and mask[ny][nx] == "L" and (nx, ny) not in seen:
                        seen.add((nx, ny))
                        todo.append((nx, ny))
            xs, ys = [c[0] for c in cells], [c[1] for c in cells]
            boxes.append((min(xs), min(ys), max(xs), max(ys)))
    return sorted(boxes)


def pupil_columns(w, gaze, left):
    if gaze > 0:
        return [w - 2, w - 1]
    if gaze < 0:
        return [0, 1]
    if w == 5:
        return [2, 3] if left else [1, 2]   # both a little toward the nose: looking at you
    return [1, 2] if w == 4 else [w // 2]


def pain_level(name):
    digits = [ch for ch in name if ch.isdigit()]
    return 4 if name == "STFDEAD0" else int(digits[0]) if digits else 0


def paint_eyes(name, can, mask, new):
    """White glass with a black pupil (pink from pain level 2 on, gold in god mode); the
    original blood stays."""
    gaze, style = EYES[name]
    glass = GOLD if style == "gold" else PINK if pain_level(name) >= 2 else GLASS
    for i, (x0, y0, x1, y1) in enumerate(lens_boxes(mask)):
        w = x1 - x0 + 1
        cells = [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if can[y][x] is not None]
        for x, y in cells:
            if style == "gold" or not is_blood(can[y][x]):
                new[y][x] = glass[min(y - y0, len(glass) - 1)]
        black = []
        if style in ("open", "angry"):
            black = [(x0 + c, y0 + 1) for c in pupil_columns(w, gaze, i == 0)]
            if style == "angry":                  # lids slanting down to the nose
                inner = [w - 2, w - 1] if i == 0 else [0, 1]
                black += [(x0 + c, y0) for c in inner]
        elif style == "wide":
            black = [(x0 + w // 2, y0 + 1)]
        elif style == "closed":
            black = [(x, y0 + 1) for x in range(x0 + 1, x1)]
        for x, y in black:
            if can[y][x] is not None:
                new[y][x] = 0


# --- WAD and patches --------------------------------------------------------------------

def read_wad(path):
    data = Path(path).read_bytes()
    ident, count, diroff = struct.unpack_from("<4sii", data, 0)
    if ident not in (b"IWAD", b"PWAD"):
        sys.exit(f"{path}: not a WAD")
    lumps = []
    for i in range(count):
        off, size, name = struct.unpack_from("<ii8s", data, diroff + 16 * i)
        lumps.append([name.rstrip(b"\0").decode("latin-1"), data[off:off + size]])
    return ident, lumps


def write_wad(path, ident, lumps):
    out = bytearray(12)
    directory = bytearray()
    for name, data in lumps:
        directory += struct.pack("<ii8s", len(out), len(data), name.encode("latin-1"))
        out += data
    struct.pack_into("<4sii", out, 0, ident, len(lumps), len(out))
    Path(path).write_bytes(bytes(out + directory))


def pixels(patch):
    """Yields (byte offset, screen x, screen y) of every pixel of a Doom patch."""
    w, h, left, top = struct.unpack_from("<hhhh", patch, 0)
    for x in range(w):
        p = struct.unpack_from("<I", patch, 8 + 4 * x)[0]
        while patch[p] != 0xFF:
            row, length = patch[p], patch[p + 1]
            for k in range(length):
                yield p + 3 + k, x - left, row + k - top
            p += length + 4


def canvas(patch):
    can = [[None] * CW for _ in range(CH)]
    for off, x, y in pixels(patch):
        can[y][x] = patch[off]
    return can


def repaint_patch(name, patch):
    can = canvas(patch)
    mask = placed(name)
    new = [row[:] for row in can]
    for y in range(CH):
        for x in range(CW):
            if can[y][x] is not None and mask[y][x] not in " ML":
                new[y][x] = repaint(can, x, y, mask[y][x])
    paint_eyes(name, can, mask, new)
    out = bytearray(patch)
    for off, x, y in pixels(patch):
        out[off] = new[y][x]
    return bytes(out)


def faces_hash(lumps):
    h = hashlib.sha256()
    for name in sorted(FRAMES):
        data = lumps[name]
        h.update(name.encode() + struct.pack("<I", len(data)) + data)
    return h.hexdigest()


# --- preview ----------------------------------------------------------------------------

def write_png(path, w, h, rgb):
    raw = b"".join(b"\0" + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))

    def chunk(kind, body):
        return (struct.pack(">I", len(body)) + kind + body +
                struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    Path(path).write_bytes(png)


def preview(path, before, after, playpal, scale=4):
    """Original and repainted faces side by side, 6 rows of 7 faces."""
    names = sorted(FRAMES, key=lambda n: (n[3:-1], n))
    cols, cell_w, cell_h = 7, (2 * 30 + 2) * scale, 34 * scale
    w, h = cols * cell_w, ((len(names) + cols - 1) // cols) * cell_h
    rgb = bytearray(bytes((40, 40, 60)) * (w * h))
    for i, name in enumerate(names):
        ox, oy = (i % cols) * cell_w, (i // cols) * cell_h
        for half, lumps in enumerate((before, after)):
            can = canvas(lumps[name])
            for y in range(CH):
                for x in range(30):
                    c = can[y][x]
                    if c is None:
                        continue
                    col = playpal[3 * c:3 * c + 3]
                    for yy in range(scale):
                        row = (oy + y * scale + yy) * w
                        for xx in range(scale):
                            px = ox + (half * 31 + x) * scale + xx
                            rgb[3 * (row + px):3 * (row + px) + 3] = col
    write_png(path, w, h, rgb)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inwad")
    ap.add_argument("outwad")
    ap.add_argument("--preview", metavar="PNG", help="also write the faces before/after as a picture")
    args = ap.parse_args()

    ident, lumps = read_wad(args.inwad)
    index = {name: i for i, (name, _) in enumerate(lumps)}
    missing = [n for n in FRAMES if n not in index]
    if missing:
        print(f"prusa_face: {len(missing)} face lumps missing ({missing[0]}...), faces unchanged")
    else:
        before = {n: lumps[index[n]][1] for n in FRAMES}
        digest = faces_hash(before)
        if digest != KNOWN_FACES:
            print("prusa_face: the faces in this WAD are not the DOOM 1.9 ones the overlays were drawn "
                  "for, faces unchanged")
        else:
            after = {n: repaint_patch(n, before[n]) for n in FRAMES}
            for n in FRAMES:
                lumps[index[n]][1] = after[n]
            print(f"prusa_face: repainted {len(FRAMES)} status bar faces (cap, glasses, beard)")
            if args.preview:
                if "PLAYPAL" not in index:
                    sys.exit("prusa_face: no PLAYPAL for the preview")
                preview(args.preview, before, after, lumps[index["PLAYPAL"]][1])
                print(f"prusa_face: wrote {args.preview}")
    write_wad(args.outwad, ident, lumps)


if __name__ == "__main__":
    main()
