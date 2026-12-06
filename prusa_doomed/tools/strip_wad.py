#!/usr/bin/env python3
"""Make an IWAD smaller so it fits the ~1.6 MB of flash left after the engine.

Run this on the original IWAD (e.g. shareware doom1.wad) BEFORE tools/gba_wad.py:
  - keeps only the maps you list (gba_wad.py then also drops the wall textures and
    flats that only the removed maps used),
  - drops the demos whose map is gone (the engine skips missing demos),
  - drops the sprites of monsters that none of the kept maps contains, with their
    projectiles (e.g. barons and their fireballs when E1M8 is not kept), the sprites of
    weapons the player cannot get there (on screen, flash, pickup, projectile; cheats
    can't be typed on the printer, and the easter egg's Prusament spool only gives the
    weapons whose sprites are in the WAD) and the player sprite PLAY (single player: you never
    see yourself) except the dead and gibbed marines lying around in the maps (all of
    PLAY stays when a map has a second player 1 start, a "voodoo doll"),
  - drops the "E1M2: Containment Area"-style level names of the maps not kept (the
    intermission shows only the kept ones), the Load/Save Game and episode menu
    graphics (the printer has no saved games; with one episode there is no episode
    menu) and the M_DOOM logo (the printer's main menu doesn't show it),
  - drops CREDIT (only the Ultimate Doom finale shows it) and HELP1 (unused),
  - drops the sound effects except the PC speaker versions of the player's weapon
    sounds (DPPISTOL etc., ~0.3 KB: the printer plays them over the music) and keeps
    the music of the kept maps plus title, intermission and victory (D_INTRO, D_INTER,
    D_VICTOR),
  - with --drop-pics also HELP2, the "order DOOM" page at the end of the shareware
    episode (the engine then shows a black screen there), ~37 KB.

Only for the xBuddy engine (engine/source, XBUDDY): it plays the kept maps in the vanilla
order and never asks for the dropped graphics.

Example:
  python3 tools/strip_wad.py doom1.wad doom1-small.wad --maps E1M1,E1M9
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
    16:   ("CYBR", "MISL"),           # cyberdemon fires the rocket launcher's rockets
    # corpses lying around use the monster's sprite (tools/gbawad/infotables.cpp)
    18:   ("POSS",),                  # dead zombieman
    19:   ("SPOS",),                  # dead shotgun guy
    20:   ("TROO",),                  # dead imp
    21:   ("SARG",),                  # dead demon
    22:   ("HEAD",),                  # dead cacodemon
    23:   ("SKUL",),                  # dead lost soul
}

# The player sprite in a single player game: you never see yourself, only the dead
# (frame N) and gibbed (frame W) marines lying around. The engine needs every frame of
# a sprite, so the others become an empty 1x1 picture (stored once).
PLAYER_CORPSE_FRAMES = {15: "N", 10: "W", 12: "W"}
EMPTY_PATCH = struct.pack("<hhhhi", 1, 1, 0, 0, 12) + b"\xff"  # 1 column, no posts

# Sprites of each weapon the player can pick up (doomednum): on screen, muzzle flash,
# pickup and what only that weapon fires. Fist and pistol are always there.
WEAPON_SPRITES = {
    2001: ("SHTG", "SHTF", "SHOT"),                          # shotgun
    82:   ("SHT2", "SGN2"),                                  # super shotgun (Doom 2)
    2002: ("CHGG", "CHGF", "MGUN"),                          # chaingun
    2003: ("MISG", "MISF", "LAUN", "MISL"),                  # rocket launcher, rocket
    2004: ("PLSG", "PLSF", "PLAS", "PLSS", "PLSE"),          # plasma rifle, its shots
    2005: ("SAWG", "CSAW"),                                  # chainsaw
    2006: ("BFGG", "BFGF", "BFUG", "BFS1", "BFE1", "BFE2"),  # BFG 9000, its ball
}
# Monsters that drop a weapon when killed.
WEAPON_DROPS = {9: 2001, 65: 2002}  # shotgun guy: shotgun, heavy weapon dude: chaingun

# Graphics the xBuddy engine never draws: no saved games (engine/source/m_menu.c has no
# Load/Save Game menus with XBUDDY), no M_DOOM logo on the main menu.
UNUSED_MENU = {"M_DOOM", "M_LOADG", "M_SAVEG", "M_LSLEFT", "M_LSCNTR", "M_LSRGHT"}
# The episode menu, skipped when the WAD has the maps of one episode only.
EPISODE_MENU = {"M_EPISOD", "M_EPI1", "M_EPI2", "M_EPI3", "M_EPI4"}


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
    """Thing types a single player game spawns, at any skill (p_mobj.c P_SpawnMapThing)."""
    types = set()
    for i in range(0, len(things) - 9, 10):
        kind, flags = struct.unpack_from("<hh", things, i + 6)
        if kind == 1 or (not flags & 16 and flags & 7):  # 16: multiplayer only, 1-4: skills
            types.add(kind)
    return types


def player_starts(things):
    """Player 1 starts: every one spawns a player, all but the last stay as voodoo dolls."""
    return sum(1 for i in range(0, len(things) - 9, 10) if struct.unpack_from("<h", things, i + 6)[0] == 1)


def level_name(mapname):
    """Intermission graphic with the map's name (engine/source/wi_stuff.c WI_levelNameLump)."""
    if mapname.startswith("MAP"):
        return f"CWILV{int(mapname[3:]) - 1:02d}"
    return f"WILV{int(mapname[1]) - 1}{int(mapname[3]) - 1}"


def is_level_name(name):
    return (len(name) == 6 and name.startswith("WILV") and name[4:].isdigit()) or \
           (len(name) == 7 and name.startswith("CWILV") and name[5:].isdigit())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inwad")
    ap.add_argument("outwad")
    ap.add_argument("--maps", required=True, help="comma separated, e.g. E1M1,E1M2")
    ap.add_argument("--drop-pics", action="store_true", help="also drop HELP2 (black screen at the episode end)")
    ap.add_argument("--keep-audio", action="store_true", help="keep all sounds and music")
    ap.add_argument("--no-music", action="store_true", help="drop the music too (saves ~60-150 KB)")
    ap.add_argument("--keep-sprites", action="store_true", help="keep all sprites (also monsters and weapons absent from the maps, the player)")
    ap.add_argument("--drop-sprites", default="", help="extra sprite prefixes to drop, e.g. SKUL. "
                    "Only drop what none of the kept maps uses!")
    args = ap.parse_args()

    keep_maps = {m.strip().upper() for m in args.maps.split(",") if m.strip()}
    keep_music = set() if args.no_music else {"D_" + m for m in keep_maps} | {"D_INTRO", "D_INTER", "D_VICTOR"}
    commercial = any(m.startswith("MAP") for m in keep_maps)
    retail = any(m.startswith("E4") for m in keep_maps)
    ident, lumps = read_wad(args.inwad)

    # What the kept maps contain in a single player game (all skills).
    present = set()
    voodoo = False
    for i, (name, _) in enumerate(lumps):
        if is_map_marker(name) and name in keep_maps and i + 1 < len(lumps) and lumps[i + 1][0] == "THINGS":
            present |= thing_types(lumps[i + 1][1])
            voodoo |= player_starts(lumps[i + 1][1]) > 1
    present |= {WEAPON_DROPS[t] for t in present if t in WEAPON_DROPS}
    drop_spr = {p.strip().upper() for p in args.drop_sprites.split(",") if p.strip()}
    if not args.keep_sprites and not commercial:  # Doom 2's cast finale shows every monster
        optional = {**MONSTER_SPRITES, **WEAPON_SPRITES}
        needed = {s for t in present if t in optional for s in optional[t]}
        drop_spr |= {s for sprites in optional.values() for s in sprites} - needed
    # None: keep the player sprite as it is; else the frames to keep (empty: drop it).
    play_frames = None
    if not args.keep_sprites and not commercial and not voodoo:  # Doom 2's cast shows the player
        play_frames = {PLAYER_CORPSE_FRAMES[t] for t in present if t in PLAYER_CORPSE_FRAMES}
        if not play_frames:
            drop_spr.add("PLAY")
    drop_pages = {"HELP1"} | (set() if retail else {"CREDIT"}) | ({"HELP2"} if args.drop_pics else set())
    drop_menu = set(UNUSED_MENU)
    if not commercial and len({m[:2] for m in keep_maps}) == 1:
        drop_menu |= EPISODE_MENU
    keep_names = {level_name(m) for m in keep_maps}

    out = []
    i = 0
    found = set()
    dropped = {}
    in_sprites = False

    sprite_names = set()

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
            drop("sprites", name, len(data))
            sprite_names.add(name[:4])
            i += 1
            continue
        elif in_sprites and name[:4] == "PLAY" and play_frames and not ({name[4], name[6:7]} & play_frames):
            drop("player frames (made empty)", name, len(data) - len(EMPTY_PATCH))
            out.append([name, EMPTY_PATCH])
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
        if name in drop_menu:
            drop("menu graphics", name, len(data))
            i += 1
            continue
        if is_level_name(name) and name not in keep_names:
            drop("level names", name, len(data))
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
        detail = f" ({' '.join(sorted(sprite_names))})" if kind == "sprites" else ""
        print(f"  dropped {kind}: {n} lumps, {size / 1024:.1f} KB{detail}")


if __name__ == "__main__":
    main()
