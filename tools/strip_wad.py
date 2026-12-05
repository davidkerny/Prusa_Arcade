#!/usr/bin/env python3
"""Make an IWAD smaller so it fits the ~1.6 MB of flash left after the engine.

Run this on the original IWAD (e.g. shareware doom1.wad) BEFORE tools/gba_wad.py:
  - keeps only the maps you list (gba_wad.py then also drops the wall textures and
    flats that only the removed maps used),
  - drops the demos whose map is gone (the engine skips missing demos),
  - drops the sprites of monsters that none of the kept maps contains, with their
    projectiles (e.g. barons and their fireballs when E1M8 is not kept),
  - drops CREDIT (only the Ultimate Doom finale shows it) and HELP1 (unused),
  - drops the sound effects except the PC speaker versions of the player's weapon
    sounds (DPPISTOL etc., ~0.3 KB: the printer plays them over the music) and keeps
    the music of the kept maps plus title, intermission and victory (D_INTRO, D_INTER,
    D_VICTOR),
  - with --drop-pics also HELP2, the "order DOOM" page at the end of the shareware
    episode (the engine then shows a black screen there), ~37 KB.

Example:
  python3 tools/strip_wad.py doom1.wad doom1-small.wad --maps E1M1,E1M2
"""
import argparse
import struct
import sys
from pathlib import Path

MAP_LUMPS = 10  # THINGS LINEDEFS SIDEDEFS VERTEXES SEGS SSECTORS NODES SECTORS REJECT BLOCKMAP

# PC speaker sounds the printer plays (platform/xbuddy, s_sound.c): the player's weapons.
WEAPON_SOUNDS = {"DPPISTOL", "DPSHOTGN", "DPDSHTGN", "DPSAWFUL", "DPSAWHIT", "DPPUNCH",
                 "DPRLAUNC", "DPPLASMA", "DPBFG"}

# Sprites that only these monsters use (with their own projectiles), by doomednum.
# Rockets (MISL), bullet puffs (PUFF), blood, gibs and teleport fog are shared with
# the player or the world and always stay.
MONSTER_SPRITES = {
    3004: ("POSS",),                  # zombieman
    9:    ("SPOS",),                  # shotgun guy
    65:   ("CPOS",),                  # heavy weapon dude
    3001: ("TROO", "BAL1"),           # imp + fireball
    3002: ("SARG",),                  # demon
    58:   ("SARG",),                  # spectre
    3006: ("SKUL",),                  # lost soul
    71:   ("PAIN", "SKUL"),           # pain elemental spits lost souls
    3005: ("HEAD", "BAL2"),           # cacodemon
    3003: ("BOSS", "BAL7"),           # baron of hell
    69:   ("BOS2", "BAL7"),           # hell knight
    16:   ("CYBR",),                  # cyberdemon
    7:    ("SPID",),                  # spider mastermind
    68:   ("BSPI", "APLS", "APBX"),   # arachnotron
    67:   ("FATT", "MANF"),           # mancubus
    66:   ("SKEL", "FATB"),           # revenant
    64:   ("VILE", "FIRE"),           # arch-vile
    84:   ("SSWV",),                  # wolfenstein SS
    72:   ("KEEN",),                  # commander keen
    88:   ("BBRN",),                  # boss brain
    89:   ("BOSF", "FIRE"),           # boss shooter (spawn cubes)
}


def read_wad(path):
    data = Path(path).read_bytes()
    ident, n, off = struct.unpack_from("<4sii", data, 0)
    lumps = []
    for i in range(n):
        pos, size, name = struct.unpack_from("<ii8s", data, off + 16 * i)
        lumps.append([name.split(b"\0")[0].decode("ascii", "replace").upper(), data[pos:pos + size]])
    return ident, lumps


def is_map_marker(name):
    return (len(name) == 4 and name[0] == "E" and name[2] == "M" and name[1].isdigit() and name[3].isdigit()) or \
           (len(name) == 5 and name.startswith("MAP") and name[3:].isdigit())


def demo_map(data, commercial):
    """Map a vanilla demo plays (the engine's D_DemoPlayable reads it the same way)."""
    if len(data) >= 4 and 104 <= data[0] <= 111:
        episode, mapnum = data[2], data[3]
    elif len(data) >= 3 and data[0] <= 4:
        episode, mapnum = data[1], data[2]
    else:
        return None
    return f"MAP{mapnum:02d}" if commercial else f"E{episode}M{mapnum}"


def thing_types(things):
    return {struct.unpack_from("<h", things, i + 6)[0] for i in range(0, len(things) - 9, 10)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inwad")
    ap.add_argument("outwad")
    ap.add_argument("--maps", required=True, help="comma separated, e.g. E1M1,E1M2")
    ap.add_argument("--drop-pics", action="store_true", help="also drop HELP2 (black screen at the episode end)")
    ap.add_argument("--keep-audio", action="store_true", help="keep all sounds and music")
    ap.add_argument("--no-music", action="store_true", help="drop the music too (saves ~60-150 KB)")
    ap.add_argument("--keep-sprites", action="store_true", help="keep the sprites of monsters absent from the maps")
    ap.add_argument("--drop-sprites", default="", help="extra sprite prefixes to drop, e.g. SKUL. "
                    "Only drop what none of the kept maps uses!")
    args = ap.parse_args()

    keep_maps = {m.strip().upper() for m in args.maps.split(",") if m.strip()}
    keep_music = set() if args.no_music else {"D_" + m for m in keep_maps} | {"D_INTRO", "D_INTER", "D_VICTOR"}
    commercial = any(m.startswith("MAP") for m in keep_maps)
    retail = any(m.startswith("E4") for m in keep_maps)
    ident, lumps = read_wad(args.inwad)

    # Which monsters the kept maps contain (all skills, single and multiplayer).
    present = set()
    for i, (name, _) in enumerate(lumps):
        if is_map_marker(name) and name in keep_maps and i + 1 < len(lumps) and lumps[i + 1][0] == "THINGS":
            present |= thing_types(lumps[i + 1][1])
    drop_spr = {p.strip().upper() for p in args.drop_sprites.split(",") if p.strip()}
    if not args.keep_sprites and not commercial:  # Doom 2's cast finale shows every monster
        needed = {s for t in present if t in MONSTER_SPRITES for s in MONSTER_SPRITES[t]}
        drop_spr |= {s for sprites in MONSTER_SPRITES.values() for s in sprites} - needed
    drop_pages = {"HELP1"} | (set() if retail else {"CREDIT"}) | ({"HELP2"} if args.drop_pics else set())

    out = []
    i = 0
    found = set()
    dropped = {}
    in_sprites = False

    def drop(kind, name, size):
        n, s = dropped.get(kind, (0, 0))
        dropped[kind] = (n + 1, s + size)

    while i < len(lumps):
        name, data = lumps[i]
        if name in ("S_START", "SS_START"):
            in_sprites = True
        elif name in ("S_END", "SS_END"):
            in_sprites = False
        elif in_sprites and name[:4] in drop_spr:
            drop("sprites " + name[:4], name, len(data))
            i += 1
            continue
        if is_map_marker(name):
            block = lumps[i:i + 1 + MAP_LUMPS]
            if name in keep_maps:
                out.extend(block)
                found.add(name)
            i += 1 + MAP_LUMPS
            continue
        if name.startswith("DEMO") and demo_map(data, commercial) not in keep_maps:
            drop("demos", name, len(data))
            i += 1
            continue
        if name in drop_pages:
            drop("pages", name, len(data))
            i += 1
            continue
        if not args.keep_audio:
            is_sfx = (name.startswith(("DS", "DP")) and name not in WEAPON_SOUNDS) or \
                name in ("GENMIDI", "DMXGUS")
            is_music = name.startswith("D_")
            if is_sfx or (is_music and name not in keep_music):
                drop("music" if is_music else "sound effects", name, len(data))
                i += 1
                continue
        out.append([name, data])
        i += 1

    missing = keep_maps - found
    if missing:
        sys.exit(f"maps not in {args.inwad}: {', '.join(sorted(missing))}")

    # write
    header_size = 12
    blob = bytearray()
    directory = bytearray()
    pos = header_size
    for name, data in out:
        directory += struct.pack("<ii8s", pos, len(data), name.encode("ascii")[:8].ljust(8, b"\0"))
        blob += data
        pos += len(data)
    Path(args.outwad).write_bytes(struct.pack("<4sii", ident, len(out), pos) + bytes(blob) + bytes(directory))
    total = pos + len(directory)
    print(f"{args.outwad}: {len(out)} lumps, {total / 1024:.0f} KB, maps: {', '.join(sorted(found))}")
    for kind, (n, size) in sorted(dropped.items()):
        print(f"  dropped {kind}: {n} lumps, {size / 1024:.1f} KB")


if __name__ == "__main__":
    main()
