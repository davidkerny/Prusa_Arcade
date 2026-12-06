#!/usr/bin/env python3
"""GbaWadUtil (GBADoom's WAD converter) rewritten in Python for the xBuddy port.

Turns an IWAD (usually the output of strip_wad.py) into the processed WAD that
the GBADoom engine reads straight from flash:
  - map lumps converted to the engine's structs (lines, segs, sides with texture
    numbers, compressed BLOCKMAP, SECLINES), VERTEXES dropped,
  - wall textures composited into deduplicated 128-pixel columns (TEXCOLS,
    COLPOOL, COLRUNS), wall patches and PNAMES dropped,
  - PLAYPAL as RGB15 for every gamma level (GBAPAL),
  - full-screen pictures as raw 240x160 pixels,
  - music (MUS) as type-0 MIDI,
  - the dehackable tables (GBASTATE, GBAMOBJ, GBAWEAP, GBAMISC, GBATEXT),
  - only the lumps the engine reads.

It follows GBADoom's tools/GbaWadUtil (wadprocessor.cpp, usedlumps.cpp,
dehacked.cpp, mus2mid.cpp, wadfile.cpp) step for step: same order, same output.
Left out, because the xBuddy build doesn't need them: PWAD merging, DeHackEd
patches, the GUS instrument bank and resampling of the sound effects (only
music plays; strip_wad.py drops the sound effects).

The tables come from tools/gbawad/infotables.cpp and texts.c, compiled with the
firmware's own ARM compiler (the Makefile does it). This script only copies
their bytes out of the object files, so they have exactly the engine's layout.

Example:
  python3 tools/gba_wad.py doom1-small.wad doom1-gba.wad \\
      --tables build/gbawad/infotables.o --texts build/gbawad/texts.o
"""
import argparse
import math
import re
import struct
import sys
from pathlib import Path

DOOM_IWAD_VERSION = 15          # engine/include/doom_iwad.h
DOOM_IWAD_VERSION_LUMP = "GBAVER"
RAWPAGE_WIDTH, RAWPAGE_HEIGHT = 240, 160
BUNNYPIC_WIDTH = RAWPAGE_WIDTH * 2
GBAPAL_GAMMA_LEVELS, GBAPAL_PALETTES, GBAPAL_COLOURS = 5, 14, 256
NO_INDEX = 0xFFFF
ML_TWOSIDED = 4
FRACBITS = 16

# Map lump offsets from the marker, before ProcessLevel removes VERTEXES.
ML_THINGS, ML_LINEDEFS, ML_SIDEDEFS, ML_VERTEXES, ML_SEGS, ML_SSECTORS, ML_NODES, \
    ML_SECTORS, ML_REJECT, ML_BLOCKMAP, ML_SECLINES = range(1, 12)

# xBuddy: things x 100 + sectors x 42 bytes must fit the zone next to the rest
# of the level. GbaWadUtil warns at 200 KB for the GBA's 256 KB zone; the
# xBuddy heap is about 160 KB.
LEVEL_MEMORY_LIMIT = 110 * 1024


def warn(msg):
    print("warning: " + msg, file=sys.stderr)


def die(msg):
    sys.exit("error: " + msg)


# ---------------------------------------------------------------------------
# WAD file (wadfile.cpp)
# ---------------------------------------------------------------------------

class Wad:
    def __init__(self):
        self.lumps = []  # [name (upper case), bytes]

    @staticmethod
    def load(path):
        data = Path(path).read_bytes()
        ident, count, dirofs = struct.unpack_from("<4sii", data, 0)
        if ident not in (b"IWAD", b"PWAD"):
            die(f"{path} is not a WAD")
        w = Wad()
        for i in range(count):
            pos, size, name = struct.unpack_from("<ii8s", data, dirofs + 16 * i)
            w.lumps.append([name.split(b"\0")[0].decode("latin-1").upper(), data[pos:pos + size]])
        return w

    def find(self, name):
        """Index of the last lump called name, or -1 (GetLumpByName)."""
        name = name.upper()
        for i in range(len(self.lumps) - 1, -1, -1):
            if self.lumps[i][0] == name:
                return i
        return -1

    def get(self, name):
        i = self.find(name)
        return self.lumps[i][1] if i >= 0 else None

    def append(self, name, data):
        self.lumps.append([name, bytes(data)])

    def merge(self, other, source):
        """MergeWadFile: namespace markers count within the WAD they are in."""
        marker = re.compile(r"^([PFS])(\1|\d)?_(START|END)$")
        open_starts = {}
        for name, data in other.lumps:
            m = marker.match(name)
            if m:
                starts = open_starts.setdefault(m.group(1), [])
                if m.group(3) == "START":
                    starts.append(name)
                elif starts:
                    starts.pop()
                else:
                    warn(f"{source}: {name} has no start, so it's left out.")
                    continue
            self.lumps.append([name, data])
        for starts in open_starts.values():
            while starts:
                end = starts.pop().replace("_START", "_END")
                warn(f"{source}: {end.replace('_END', '_START')} has no end, so it's closed at the end of the WAD.")
                self.lumps.append([end, b""])

    def save(self):
        """SaveWadFile: directory first, lump data 4-aligned, identical data stored once."""
        def up4(x):
            return (x + 3) & ~3

        directory = bytearray()
        offset = up4(12 + 16 * len(self.lumps))
        written = {}
        blobs = []
        for name, data in self.lumps:
            pos = 0
            if data:
                if data in written:
                    pos = written[data]
                else:
                    pos = offset
                    written[data] = offset
                    blobs.append((offset, data))
                    offset = up4(offset + len(data))
            directory += struct.pack("<ii8s", pos, len(data), name.upper().encode("latin-1")[:8])
        out = bytearray(struct.pack("<4sii", b"IWAD", len(self.lumps), 12))
        out += directory
        for pos, data in blobs:
            out += bytes(pos - len(out))
            out += data
        return bytes(out)


def name8(raw):
    """LumpName8: up to 8 characters, up to a NUL, upper case."""
    return raw[:8].split(b"\0")[0].decode("latin-1").upper()


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


# ---------------------------------------------------------------------------
# ARM object files with the engine's tables (infotables.cpp, texts.c)
# ---------------------------------------------------------------------------

def elf_objects(path):
    """Data objects (name -> bytes) of an ELF32 little-endian relocatable object."""
    data = Path(path).read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        die(f"{path}: not a 32 bit little endian ELF file (build it with arm-none-eabi-gcc)")
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", data, 0x2E)
    sections = []
    for i in range(shnum):
        name, stype, flags, addr, offset, size, link, info, align, entsize = \
            struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize)
        sections.append({"type": stype, "offset": offset, "size": size, "link": link, "info": info})
    relocated = {s["info"] for s in sections if s["type"] in (4, 9) and s["size"]}  # SHT_RELA, SHT_REL
    objects = {}
    for symtab in (s for s in sections if s["type"] == 2):  # SHT_SYMTAB
        strtab = sections[symtab["link"]]
        for k in range(symtab["size"] // 16):
            st_name, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", data, symtab["offset"] + 16 * k)
            if info & 0xF != 1 or not 0 < shndx < len(sections):  # STT_OBJECT in a real section
                continue
            end = data.index(b"\0", strtab["offset"] + st_name)
            sym = data[strtab["offset"] + st_name:end].decode()
            if shndx in relocated:
                die(f"{path}: {sym} needs relocations, it can't be copied as plain data")
            sec = sections[shndx]
            if sec["type"] == 8:  # SHT_NOBITS
                objects[sym] = bytes(size)
            else:
                objects[sym] = data[sec["offset"] + value:sec["offset"] + value + size]
    return objects


# ---------------------------------------------------------------------------
# Lists the engine reads by name (usedlumps.cpp)
# ---------------------------------------------------------------------------

SPRITE_NAMES = (
    "TROO SHTG PUNG PISG PISF SHTF SHT2 CHGG CHGF MISG MISF SAWG PLSG PLSF BFGG BFGF BLUD PUFF BAL1 BAL2 "
    "PLSS PLSE MISL BFS1 BFE1 BFE2 TFOG IFOG PLAY POSS SPOS VILE FIRE FATB FBXP SKEL MANF FATT CPOS SARG "
    "HEAD BAL7 BOSS BOS2 SKUL SPID BSPI APLS APBX CYBR PAIN SSWV KEEN BBRN BOSF ARM1 ARM2 BAR1 BEXP FCAN "
    "BON1 BON2 BKEY RKEY YKEY BSKU RSKU YSKU STIM MEDI SOUL PINV PSTR PINS MEGA SUIT PMAP PVIS CLIP AMMO "
    "ROCK BROK CELL CELP SHEL SBOX BPAK BFUG MGUN CSAW LAUN PLAS SHOT SGN2 COLU SMT2 GOR1 POL2 POL5 POL4 "
    "POL3 POL1 POL6 GOR2 GOR3 GOR4 GOR5 SMIT COL1 COL2 COL3 COL4 CAND CBRA COL6 TRE1 TRE2 ELEC CEYE FSKU "
    "COL5 TBLU TGRN TRED SMBT SMGT SMRT HDB1 HDB2 HDB3 HDB4 HDB5 HDB6 POB1 POB2 BRS1 TLMP TLP2 TNT1 "
    "PSPL").split()  # PSPL: the Prusament spool, tools/prusament.py

SOUND_NAMES = (
    "PISTOL SHOTGN SGCOCK DSHTGN DBOPN DBCLS DBLOAD PLASMA BFG SAWUP SAWIDL SAWFUL SAWHIT RLAUNC RXPLOD "
    "FIRSHT FIRXPL PSTART PSTOP DOROPN DORCLS STNMOV SWTCHN SWTCHX PLPAIN DMPAIN POPAIN VIPAIN MNPAIN PEPAIN "
    "SLOP ITEMUP WPNUP OOF TELEPT POSIT1 POSIT2 POSIT3 BGSIT1 BGSIT2 SGTSIT CACSIT BRSSIT CYBSIT SPISIT "
    "BSPSIT KNTSIT VILSIT MANSIT PESIT SKLATK SGTATK SKEPCH VILATK CLAW SKESWG PLDETH PDIEHI PODTH1 PODTH2 "
    "PODTH3 BGDTH1 BGDTH2 SGTDTH CACDTH SKLDTH BRSDTH CYBDTH SPIDTH BSPDTH VILDTH KNTDTH PEDTH SKEDTH POSACT "
    "BGACT DMACT BSPACT BSPWLK VILACT NOWAY BAREXP PUNCH HOOF METAL CHGUN TINK BDOPN BDCLS ITMBK FLAME "
    "FLAMST GETPOW BOSPIT BOSCUB BOSSIT BOSPN BOSDTH MANATK MANDTH SSSIT SSDTH KEENPN KEENDT SKEACT SKESIT "
    "SKEATK RADIO").split()

MUSIC_NAMES = (
    "E1M1 E1M2 E1M3 E1M4 E1M5 E1M6 E1M7 E1M8 E1M9 E2M1 E2M2 E2M3 E2M4 E2M5 E2M6 E2M7 E2M8 E2M9 "
    "E3M1 E3M2 E3M3 E3M4 E3M5 E3M6 E3M7 E3M8 E3M9 INTER INTRO BUNNY VICTOR INTROA RUNNIN STALKS COUNTD "
    "BETWEE DOOM THE_DA SHAWN DDTBLU IN_CIT DEAD STLKS2 THEDA2 DOOM2 DDTBL2 RUNNI2 DEAD2 STLKS3 ROMERO "
    "SHAWN2 MESSAG COUNT2 DDTBL3 AMPIE THEDA3 ADRIAN MESSG2 ROMER2 TENSE SHAWN3 OPENIN EVIL ULTIMA READ_M "
    "DM2TTL DM2INT").split()

LUMP_NAMES = (
    # r_data.c, v_video.c, s_mix.c
    "TEXTURE1 TEXTURE2 TEXCOLS COLPOOL COLRUNS COLORMAP GBAPAL GUSBANK "
    # info.c
    "GBASTATE GBAMOBJ GBAWEAP GBAMISC GBATEXT "
    # d_main.c's demo loop
    "DEMO1 DEMO2 DEMO3 "
    # full-screen pictures
    "TITLEPIC INTERPIC CREDIT HELP2 VICTORY2 ENDPIC BOSSBACK BUNNYPIC "
    # m_menu.c (no M_DOOM logo on the printer; READ THIS! = controls, QUIT GAME)
    "M_NGAME M_OPTION M_LOADG M_SAVEG M_RDTHIS M_QUITG M_EPISOD M_EPI1 M_EPI2 M_EPI3 M_EPI4 "
    "M_NEWG M_SKILL M_JKILL M_ROUGH M_HURT M_ULTRA M_NMARE M_LSLEFT M_LSCNTR M_LSRGHT "
    "M_OPTTTL M_ENDGAM M_MESSG M_MSGOFF M_MSGON M_ARUN M_DETAIL M_GDLOW M_GDHIGH M_GAMMA "
    "M_SVOL M_SFXVOL M_MUSVOL M_THERML M_THERMM M_THERMR M_THERMO M_SKULL1 M_SKULL2 "
    # st_stuff.c
    "STFGOD0 STFDEAD0 "
    # wi_stuff.c
    "WIURH0 WIURH1 WISPLAT WIPCNT WICOLON WIMINUS WIF WIENTER WISCRT2 "
    "WIOSTK WIOSTI WITIME WIPAR WISUCKS WIMSTT "
    # platform/xbuddy: the player's weapon sounds, PC speaker versions
    "DPPISTOL DPSHOTGN DPDSHTGN DPSAWFUL DPSAWHIT DPPUNCH DPRLAUNC DPPLASMA DPBFG").split()

ANIM_TEXTURES = [
    ("BLODGR1", "BLODGR4"), ("SLADRIP1", "SLADRIP3"), ("BLODRIP1", "BLODRIP4"), ("FIREWALA", "FIREWALL"),
    ("GSTFONT1", "GSTFONT3"), ("FIRELAV3", "FIRELAVA"), ("FIREMAG1", "FIREMAG3"), ("FIREBLU1", "FIREBLU2"),
    ("ROCKRED1", "ROCKRED3"), ("BFALL1", "BFALL4"), ("SFALL1", "SFALL4"), ("WFALL1", "WFALL4"),
    ("DBRAIN1", "DBRAIN4")]

ANIM_FLATS = [
    ("NUKAGE1", "NUKAGE3"), ("FWATER1", "FWATER4"), ("SWATER1", "SWATER4"), ("LAVA1", "LAVA4"),
    ("BLOOD1", "BLOOD3"), ("RROCK05", "RROCK08"), ("SLIME01", "SLIME04"), ("SLIME05", "SLIME08"),
    ("SLIME09", "SLIME12")]

FLAT_NAMES = ["F_SKY1"]

MAP_LUMP_NAMES = ["THINGS", "LINEDEFS", "SIDEDEFS", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT",
                  "BLOCKMAP", "SECLINES"]


def used_lump_names():
    names = set(LUMP_NAMES)
    names |= {"DS" + n for n in SOUND_NAMES}
    names |= {"D_" + n for n in MUSIC_NAMES}
    names |= {f"STCFN{c:03d}" for c in range(ord("!"), ord("_") + 1)}
    for i in range(10):
        names |= {f"STGANUM{i}", f"STYSNUM{i}", f"WINUM{i}"}
    for i in range(6):
        names |= {f"STKEYS{i}", f"STGNUM{i + 2}"}
    for i in range(5):
        names |= {f"STFST{i}{j}" for j in range(3)}
        names |= {f"STFTR{i}0", f"STFTL{i}0", f"STFOUCH{i}", f"STFEVL{i}", f"STFKILL{i}"}
    names |= {f"WIMAP{e}" for e in range(3)}
    names |= {f"WILV{e}{m}" for e in range(4) for m in range(9)}
    names |= {f"CWILV{m:02d}" for m in range(32)}
    names |= {f"END{s}" for s in range(7)}
    return names


def map_names(wad):
    """MapNames: MAP01-MAP32 if there is a MAP01, else E1M1-E4M9."""
    if wad.find("MAP01") != -1:
        cand = [f"MAP{m:02d}" for m in range(1, 33)]
    else:
        cand = [f"E{e}M{m}" for e in range(1, 5) for m in range(1, 10)]
    return [m for m in cand if wad.find(m) != -1]


# ---------------------------------------------------------------------------
# ProcessDehacked (dehacked.cpp): the default tables, finale texts rewrapped
# ---------------------------------------------------------------------------

FINALE_LEFT = 10
FINALE_WIDTH = 240 - FINALE_LEFT
QT_SPACE = b" \t\n\v\f\r"


def rewrap_finale_text(text, char_width):
    def width(s):
        return sum(char_width[ord(chr(c).upper()) if c < 128 else c] for c in s)

    lines_in = text.split(b"\n")
    out = []
    i = 0
    while i < len(lines_in):
        end = i
        fits = True
        while end < len(lines_in) and lines_in[end].strip(QT_SPACE):
            fits &= width(lines_in[end]) <= FINALE_WIDTH
            end += 1
        if end == i:
            out.append(lines_in[i])
            i += 1
            continue
        if fits:
            out.extend(lines_in[i:end])
        else:
            line = b""
            for j in range(i, end):
                for word in lines_in[j].split():
                    nxt = word if not line else line + b" " + word
                    if line and width(nxt) > FINALE_WIDTH:
                        out.append(line)
                        line = word
                    else:
                        line = nxt
            out.append(line)
        i = end
    return b"\n".join(out)


def process_dehacked(wad, tables, texts_obj):
    for sym in ("defaultStates", "defaultMobjinfo", "defaultWeaponinfo", "defaultMiscinfo"):
        if sym not in tables:
            die(f"{sym} missing in the tables object")
    if "gbawad_texts" not in texts_obj or "gbawad_text_ids" not in texts_obj:
        die("gbawad_texts missing in the texts object")

    numtexts, e1text, t6text, sky1, sky4, floor4_8, rrock19 = struct.unpack("<7H", texts_obj["gbawad_text_ids"])
    parts = texts_obj["gbawad_texts"].split(b"\0")
    if len(parts) != numtexts + 2 or parts[-1] or parts[-2]:
        die("gbawad_texts doesn't hold the expected strings")
    texts = parts[:numtexts]

    char_width = [4] * 256
    for c in range(ord("!"), ord("_") + 1):
        lump = wad.get(f"STCFN{c:03d}")
        if lump is not None and len(lump) >= 2:
            char_width[c] = struct.unpack_from("<h", lump, 0)[0]
    for t in range(e1text, t6text + 1):
        texts[t] = rewrap_finale_text(texts[t], char_width)

    blob = bytearray(4 * numtexts)
    for t in range(numtexts):
        struct.pack_into("<I", blob, 4 * t, len(blob))
        blob += texts[t] + b"\0"

    wad.append("GBASTATE", tables["defaultStates"])
    wad.append("GBAMOBJ", tables["defaultMobjinfo"])
    wad.append("GBAWEAP", tables["defaultWeaponinfo"])
    wad.append("GBAMISC", tables["defaultMiscinfo"])
    wad.append("GBATEXT", blob)

    return {"texts": texts, "sky": (sky1, sky4), "finale_flats": (floor4_8, rrock19)}


# ---------------------------------------------------------------------------
# RemoveOverriddenMaps
# ---------------------------------------------------------------------------

def remove_overridden_maps(wad):
    map_lumps = {"THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS",
                 "REJECT", "BLOCKMAP"}
    marker = re.compile(r"^(E\dM\d|MAP\d\d)$")
    i = 0
    while i + 1 < len(wad.lumps):
        name = wad.lumps[i][0]
        if wad.lumps[i + 1][0] != "THINGS" or not marker.match(name) or wad.find(name) <= i:
            i += 1
            continue
        end = i + 1
        seen = set()
        while end < len(wad.lumps) and wad.lumps[end][0] in map_lumps and wad.lumps[end][0] not in seen:
            seen.add(wad.lumps[end][0])
            end += 1
        del wad.lumps[i:end]


# ---------------------------------------------------------------------------
# Textures
# ---------------------------------------------------------------------------

def read_textures(data):
    """[(name, entry bytes)] of a TEXTURE1/TEXTURE2 lump."""
    count, = struct.unpack_from("<i", data, 0)
    out = []
    for i in range(count):
        ofs, = struct.unpack_from("<i", data, 4 + 4 * i)
        patchcount, = struct.unpack_from("<h", data, ofs + 20)
        out.append((data[ofs:ofs + 8], data[ofs:ofs + 22 + 10 * patchcount]))
    return out


def remove_unused_textures(wad, deh):
    textures = []  # [name, entry, lump]
    tex_lump_nums = []
    for t, lname in enumerate(("TEXTURE1", "TEXTURE2")):
        idx = wad.find(lname)
        tex_lump_nums.append(idx)
        if idx == -1:
            continue
        for raw, entry in read_textures(wad.lumps[idx][1]):
            textures.append([name8(raw), entry, t])
    if not textures:
        die("No TEXTURE1 lump: not an IWAD")

    used = [False] * len(textures)
    num_for_name = {}
    for i in range(len(textures) - 1, -1, -1):
        num_for_name[textures[i][0]] = i

    def use(name):
        i = num_for_name.get(name)
        if i is not None:
            used[i] = True

    used[0] = True
    missing = {}
    for m in map_names(wad):
        sides_idx = wad.find(m) + ML_SIDEDEFS
        sides = bytearray(wad.lumps[sides_idx][1])
        changed = False
        for s in range(len(sides) // 30):
            for field in (4, 12, 20):
                o = s * 30 + field
                name = name8(sides[o:o + 8])
                if name and not name.startswith("-") and name not in num_for_name:
                    missing.setdefault(name, m)
                    sides[o:o + 8] = b"-" + bytes(7)
                    changed = True
                    continue
                use(name)
        if changed:
            wad.lumps[sides_idx][1] = bytes(sides)
    if missing:
        warn("The maps use wall textures that aren't in the WAD, so those walls have none: " +
             ", ".join(f"{k} ({v})" for k, v in sorted(missing.items())))

    texts = deh["texts"]
    for t in range(deh["sky"][0], deh["sky"][1] + 1):
        use(texts[t].decode("latin-1"))

    for i in range(len(textures)):
        name = textures[i][0]
        if used[i] and (name.startswith("SW1") or name.startswith("SW2")):
            use(name[:2] + ("2" if name[2] == "1" else "1") + name[3:])

    for first_name, last_name in ANIM_TEXTURES:
        first, last = num_for_name.get(first_name, -1), num_for_name.get(last_name, -1)
        if first == -1 or last == -1:
            continue
        lo, hi = min(first, last), max(first, last)
        if any(used[lo:hi + 1]):
            for k in range(lo, hi + 1):
                used[k] = True

    for t, lname in enumerate(("TEXTURE1", "TEXTURE2")):
        if tex_lump_nums[t] == -1:
            continue
        entries = [textures[i][1] for i in range(len(textures)) if textures[i][2] == t and used[i]]
        out = bytearray(struct.pack("<i", len(entries)))
        pos = 4 + 4 * len(entries)
        for e in entries:
            out += struct.pack("<i", pos)
            pos += len(e)
        for e in entries:
            out += e
        wad.lumps[tex_lump_nums[t]][1] = bytes(out)
    return sum(used), len(textures)


def patch_valid(patch):
    """DrawPatch's checks, without drawing."""
    size = len(patch)
    if size < 8:
        return False
    width, height = struct.unpack_from("<hh", patch, 0)
    if width <= 0 or height <= 0 or size < 8 + width * 4:
        return False
    for c in range(width):
        post, = struct.unpack_from("<I", patch, 8 + c * 4)
        while True:
            if post >= size:
                return False
            if patch[post] == 0xFF:
                break
            length = patch[post + 1] if post + 1 < size else 0
            if post + 4 + length > size:
                return False
            post += length + 4
    return True


def process_texture_columns(wad):
    COL = 128
    pnames = wad.get("PNAMES")
    if pnames is None:
        die("No PNAMES lump: not an IWAD")
    pname_count, = struct.unpack_from("<I", pnames, 0)

    outside, anywhere = {}, {}
    depth = 0
    for name, data in wad.lumps:
        flats_or_sprites = name.startswith("F") or name.startswith("S")
        if flats_or_sprites and name.endswith("_START"):
            depth += 1
        elif flats_or_sprites and name.endswith("_END"):
            depth = max(depth - 1, 0)
        else:
            anywhere[name] = data
            if not depth:
                outside[name] = data

    patches = []
    for i in range(pname_count):
        raw = pnames[4 + i * 8:12 + i * 8]
        name = name8(raw)
        data = outside[name] if name in outside else anywhere.get(name, b"")
        if data and not patch_valid(data):
            warn(f"Wall patch {name} is not a valid patch, so textures using it are drawn without it.")
            data = b""
        patches.append(data)

    tex_lumps = []
    for lname in ("TEXTURE1", "TEXTURE2"):
        d = wad.get(lname)
        if d is not None:
            tex_lumps.append(d)
        elif lname == "TEXTURE1":
            die("No TEXTURE1 lump: not an IWAD")

    pool = bytearray()
    pool_ids = {}
    runs = bytearray()
    run_ids = {}
    table_ofs = []
    tables = bytearray()
    total_columns = 0

    for tex in tex_lumps:
        count, = struct.unpack_from("<i", tex, 0)
        for t in range(count):
            ofs, = struct.unpack_from("<i", tex, 4 + 4 * t)
            tname = name8(tex[ofs:ofs + 8])
            width, mheight = struct.unpack_from("<hh", tex, ofs + 12)
            patchcount, = struct.unpack_from("<h", tex, ofs + 20)
            mpatches = [struct.unpack_from("<hhh", tex, ofs + 22 + 10 * p) for p in range(patchcount)]
            height = min(mheight, COL)
            if mheight > COL:
                warn(f"Texture {tname} is {mheight} high. Rows past {COL} are dropped.")
            table_ofs.append(len(tables))
            tex_run_ids = bytearray()

            for x in range(width):
                dest = bytearray(COL)
                covered = [False] * COL
                for originx, originy, pidx in mpatches:
                    if pidx < 0 or pidx >= pname_count or not patches[pidx]:
                        continue
                    patch = patches[pidx]
                    pwidth, = struct.unpack_from("<h", patch, 0)
                    px = x - originx
                    if px < 0 or px >= pwidth:
                        continue
                    post, = struct.unpack_from("<i", patch, 8 + 4 * px)
                    while patch[post] != 0xFF:
                        source = post + 3
                        cnt = patch[post + 1]
                        position = originy + patch[post]
                        if position < 0:
                            source -= position
                            cnt += position
                            position = 0
                        if position + cnt > height:
                            cnt = height - position
                        if cnt > 0:
                            dest[position:position + cnt] = patch[source:source + cnt]
                            for y in range(position, position + cnt):
                                covered[y] = True
                        post += patch[post + 1] + 4

                col_runs = bytearray()
                y = 0
                while y < height:
                    if not covered[y]:
                        y += 1
                        continue
                    start = y
                    while y < height and covered[y]:
                        y += 1
                    col_runs += bytes((start, y - start))
                col_runs += b"\xff\xff"
                col_runs = bytes(col_runs)
                run_id = run_ids.get(col_runs)
                if run_id is None:
                    if len(runs) // 2 > 0xFFFF:
                        die("Too many unique texture run lists.")
                    run_id = len(runs) // 2
                    run_ids[col_runs] = run_id
                    runs += col_runs
                tex_run_ids += struct.pack("<H", run_id)

                # holes: nearest covered pixel, above on a tie
                for y in range(height):
                    if covered[y]:
                        continue
                    for d in range(1, height):
                        if y - d >= 0 and covered[y - d]:
                            dest[y] = dest[y - d]
                            break
                        if y + d < height and covered[y + d]:
                            dest[y] = dest[y + d]
                            break
                if height > 0:
                    for y in range(height, COL):
                        dest[y] = dest[y % height]

                col = bytes(dest)
                cid = pool_ids.get(col)
                if cid is None:
                    if len(pool_ids) > 0xFFFF:
                        die("Too many unique texture columns.")
                    cid = len(pool_ids)
                    pool_ids[col] = cid
                    pool += col
                tables += struct.pack("<H", cid)

            tables += tex_run_ids
            total_columns += width

    num = len(table_ofs)
    header = 4 + 4 * num
    texcols = bytearray(struct.pack("<I", num))
    for o in table_ofs:
        texcols += struct.pack("<I", header + o)
    texcols += tables

    wad.append("TEXCOLS", texcols)
    wad.append("COLPOOL", pool)
    wad.append("COLRUNS", runs)
    print(f"Texture columns: {num} textures, {total_columns} columns, {len(pool_ids)} unique, "
          f"COLPOOL {len(pool)} bytes, TEXCOLS {len(texcols)} bytes, COLRUNS {len(runs)} bytes.")
    remove_patches(wad)


def remove_patches(wad):
    start = re.compile(r"^P[P0-9]?_START$")
    end = re.compile(r"^P[P0-9]?_END$")
    depth = 0
    kept = []
    for name, data in wad.lumps:
        remove = depth > 0 or name == "PNAMES"
        if start.match(name):
            depth += 1
            remove = True
        elif end.match(name):
            depth = max(depth - 1, 0)
            remove = True
        if not remove:
            kept.append([name, data])
    wad.lumps = kept


# ---------------------------------------------------------------------------
# Music (mus2mid.cpp)
# ---------------------------------------------------------------------------

MUS_CONTROLLER_MAP = (0x00, 0x00, 0x01, 0x07, 0x0A, 0x0B, 0x5B, 0x5D, 0x40, 0x43, 0x78, 0x7B, 0x7E, 0x7F, 0x79)


class MidiTrack:
    def __init__(self):
        self.data = bytearray()
        self.delay = 0
        self.running = 0

    def varlen(self, value):
        out = [value & 0x7F]
        value >>= 7
        while value:
            out.append((value & 0x7F) | 0x80)
            value >>= 7
        self.data += bytes(reversed(out))

    def _status(self, status):
        self.varlen(self.delay)
        self.delay = 0
        if status != self.running:
            self.data.append(status)
            self.running = status

    def event(self, status, a, b=None):
        self._status(status)
        self.data.append(a & 0x7F)
        if b is not None:
            self.data.append(b & 0x7F)

    def tempo(self, t):
        self.varlen(self.delay)
        self.delay = 0
        self.running = 0
        self.data += b"\xff\x51\x03" + bytes(t)

    def end(self):
        self.varlen(self.delay)
        self.delay = 0
        self.running = 0
        self.data += b"\xff\x2f\x00"


def write_type0_midi(track, divisions):
    return (b"MThd" + bytes((0, 0, 0, 6, 0, 0, 0, 1, divisions >> 8, divisions & 0xFF)) +
            b"MTrk" + struct.pack(">I", len(track.data)) + bytes(track.data))


def mus_to_midi(mus):
    size = len(mus)
    if size < 16 or mus[:4] != b"MUS\x1a":
        return b""
    score_len, score_start = struct.unpack_from("<HH", mus, 4)
    if score_start >= size:
        return b""
    score_end = min(size, score_start + score_len)
    track = MidiTrack()
    volume = [127] * 16
    used = [False] * 16
    pos = score_start
    done = False
    while not done and pos < score_end:
        ev = mus[pos]
        pos += 1
        etype = (ev >> 4) & 7
        mch = ev & 0x0F
        ch = 9 if mch == 15 else (mch if mch < 9 else mch + 1)
        if not used[ch] and etype not in (5, 6):
            used[ch] = True
            track.event(0xB0 | ch, 0x7B, 0)
        if etype == 0:  # release key
            if pos >= score_end:
                return b""
            track.event(0x80 | ch, mus[pos], 0)
            pos += 1
        elif etype == 1:  # press key
            if pos >= score_end:
                return b""
            key = mus[pos]
            pos += 1
            if key & 0x80:
                if pos >= score_end:
                    return b""
                volume[ch] = min(mus[pos], 127)
                pos += 1
            track.event(0x90 | ch, key & 0x7F, volume[ch])
        elif etype == 2:  # pitch wheel
            if pos >= score_end:
                return b""
            bend = mus[pos] * 64
            pos += 1
            track.event(0xE0 | ch, bend & 0x7F, (bend >> 7) & 0x7F)
        elif etype == 3:  # system event
            if pos >= score_end:
                return b""
            ctrl = mus[pos]
            pos += 1
            if 10 <= ctrl <= 14:
                track.event(0xB0 | ch, MUS_CONTROLLER_MAP[ctrl], 0)
        elif etype == 4:  # change controller
            if pos + 1 >= score_end:
                return b""
            ctrl = mus[pos]
            value = min(mus[pos + 1], 127)
            pos += 2
            if ctrl == 0:
                track.event(0xC0 | ch, value)
            elif ctrl < 10:
                track.event(0xB0 | ch, MUS_CONTROLLER_MAP[ctrl], value)
        elif etype == 5:  # measure end
            pass
        elif etype == 6:  # score end
            done = True
        else:
            return b""
        if ev & 0x80:
            delay = 0
            while True:
                if pos >= score_end:
                    return b""
                b = mus[pos]
                pos += 1
                delay = (delay << 7) | (b & 0x7F)
                if not b & 0x80:
                    break
            track.delay += delay
    track.end()
    return write_type0_midi(track, 70)  # 140 ticks per second at the default tempo


def midi_to_type0(midi):
    size = len(midi)
    if size < 14 or midi[:4] != b"MThd":
        return b""
    header_len, = struct.unpack_from(">I", midi, 4)
    fmt, = struct.unpack_from(">H", midi, 8)
    divisions, = struct.unpack_from(">H", midi, 12)
    if header_len < 6 or fmt > 1:
        return b""
    if fmt == 0:
        return midi
    events = []  # (tick, order, status, data)
    end_tick = 0
    pos = 8 + header_len
    while pos + 8 <= size:
        end = min(size, pos + 8 + struct.unpack_from(">I", midi, pos + 4)[0])
        is_track = midi[pos:pos + 4] == b"MTrk"
        pos += 8
        tick = 0
        status = 0

        def varlen():
            nonlocal pos
            v = 0
            while True:
                b = midi[pos]
                pos += 1
                v = (v << 7) | (b & 0x7F)
                if not (b & 0x80 and pos < end):
                    return v

        while is_track and pos < end:
            tick += varlen()
            if pos >= end:
                break
            b = midi[pos]
            if b == 0xFF:
                if pos + 2 >= end:
                    break
                mtype = midi[pos + 1]
                pos += 2
                length = varlen()
                if mtype == 0x2F:
                    break
                if mtype == 0x51 and length >= 3 and pos + 3 <= end:
                    events.append((tick, len(events), 0xFF, midi[pos:pos + 3]))
                pos += length
                continue
            if b in (0xF0, 0xF7):
                pos += 1
                pos += varlen()
                continue
            if b & 0x80:
                status = b
                pos += 1
            elif not status:
                return b""
            nbytes = 1 if (status & 0xE0) == 0xC0 else 2
            if pos + nbytes > end:
                break
            events.append((tick, len(events), status, midi[pos:pos + nbytes]))
            pos += nbytes
        end_tick = max(end_tick, tick)
        pos = end
    events.sort(key=lambda e: (e[0], e[1]))  # stable by tick
    track = MidiTrack()
    last = 0
    for tick, _, status, data in events:
        track.delay += tick - last
        last = tick
        if status == 0xFF:
            track.tempo(data)
        elif (status & 0xE0) == 0xC0:
            track.event(status, data[0])
        else:
            track.event(status, data[0], data[1])
    track.delay += end_tick - last
    track.end()
    return write_type0_midi(track, divisions)


def process_music(wad):
    kept = []
    for name, data in wad.lumps:
        if name.startswith("D_"):
            new = midi_to_type0(data) if data[:4] == b"MThd" else mus_to_midi(data)
            if not new:
                warn(f"{name} is not a MUS or MIDI lump. Removed.")
                continue
            data = new
        kept.append([name, data])
    wad.lumps = kept


# ---------------------------------------------------------------------------
# Full-screen pictures and the palette
# ---------------------------------------------------------------------------

def draw_patch(patch, x, y, canvas, cw, ch):
    """Draw a patch on a palette-index canvas at x,y less its offsets. False if not a valid patch."""
    size = len(patch)
    if size < 8:
        return False
    width, height, lo, to = struct.unpack_from("<hhhh", patch, 0)
    if width <= 0 or height <= 0 or size < 8 + width * 4:
        return False
    x -= lo
    y -= to
    for c in range(width):
        post, = struct.unpack_from("<I", patch, 8 + c * 4)
        while True:
            if post >= size:
                return False
            if patch[post] == 0xFF:
                break
            top = patch[post]
            length = patch[post + 1] if post + 1 < size else 0
            if post + 4 + length > size:
                return False
            px = x + c
            if 0 <= px < cw:
                for i in range(length):
                    py = y + top + i
                    if 0 <= py < ch:
                        canvas[py * cw + px] = patch[post + 3 + i]
            post += length + 4
    return True


def box_weights(src, dst):
    scale = src / dst
    weights = []
    for d in range(dst):
        a = d * scale
        b = (d + 1) * scale
        row = []
        s = int(a)
        while s < b and s < src:
            w = min(b, s + 1.0) - max(a, float(s))
            if w > 1e-9:
                row.append((s, w / scale))
            s += 1
        weights.append(row)
    return weights


def downscale_page(src, sw, sh, dw, dh, playpal):
    to_linear = [math.pow(i / 255.0, 2.2) for i in range(256)]
    lin = [(to_linear[playpal[p * 3]], to_linear[playpal[p * 3 + 1]], to_linear[playpal[p * 3 + 2]])
           for p in range(256)]
    pal = [(float(playpal[i * 3]), float(playpal[i * 3 + 1]), float(playpal[i * 3 + 2])) for i in range(GBAPAL_COLOURS)]
    xw = box_weights(sw, dw)
    yw = box_weights(sh, dh)
    out = bytearray(dw * dh)
    cache = {}
    for dy in range(dh):
        rows = yw[dy]
        for dx in range(dw):
            cols = xw[dx]
            first = src[rows[0][0] * sw + cols[0][0]]
            one = True
            r = g = b = 0.0
            key = []
            for sy, wy in rows:
                base = sy * sw
                for sx, wx in cols:
                    p = src[base + sx]
                    w = wy * wx
                    if p != first:
                        one = False
                    lr, lg, lb = lin[p]
                    r += lr * w
                    g += lg * w
                    b += lb * w
                    key.append(p)
            best = first
            if not one:
                k = (r, g, b)
                best = cache.get(k)
                if best is None:
                    r = 255.0 * math.pow(r, 1.0 / 2.2)
                    g = 255.0 * math.pow(g, 1.0 / 2.2)
                    b = 255.0 * math.pow(b, 1.0 / 2.2)
                    best_err = 1e30
                    best = 0
                    for i, (pr, pg, pb) in enumerate(pal):
                        rmean = (pr + r) / 2
                        dr = pr - r
                        dg = pg - g
                        db = pb - b
                        err = (2 + rmean / 256) * dr * dr + 4 * dg * dg + (2 + (255 - rmean) / 256) * db * db
                        if err < best_err:
                            best = i
                            best_err = err
                    cache[k] = best
            out[dy * dw + dx] = best
    return bytes(out)


def remove_lumps_named(wad, name):
    wad.lumps = [l for l in wad.lumps if l[0] != name]


def process_pages(wad):
    names = ("TITLEPIC", "INTERPIC", "WIMAP0", "WIMAP1", "WIMAP2", "CREDIT", "HELP2", "VICTORY2", "ENDPIC",
             "BOSSBACK")
    pal = wad.get("PLAYPAL")
    if pal is None or len(pal) < GBAPAL_COLOURS * 3:
        die("PLAYPAL missing or too short.")

    def draw_page(name, x, canvas, cw):
        lump = wad.get(name)
        if lump is None:
            return False
        if not draw_patch(lump, x, 0, canvas, cw, 200):
            warn(f"{name} is not a valid patch, so it isn't converted. The game will stop when it shows it.")
            return False
        return True

    for name in names:
        canvas = bytearray(320 * 200)
        if draw_page(name, 0, canvas, 320):
            page = downscale_page(canvas, 320, 200, RAWPAGE_WIDTH, RAWPAGE_HEIGHT, pal)
            remove_lumps_named(wad, name)
            wad.append(name, page)

    strip = bytearray(640 * 200)
    pfub1 = draw_page("PFUB1", 320, strip, 640)
    pfub2 = draw_page("PFUB2", 0, strip, 640)
    if pfub1 or pfub2:
        page = downscale_page(strip, 640, 200, BUNNYPIC_WIDTH, RAWPAGE_HEIGHT, pal)
        remove_lumps_named(wad, "BUNNYPIC")
        wad.append("BUNNYPIC", page)
        remove_lumps_named(wad, "PFUB1")
        remove_lumps_named(wad, "PFUB2")


def to5bit(v):
    best, best_err = 0, 256
    for c in range(32):
        err = abs(((c << 3) | (c >> 2)) - v)
        if err < best_err:
            best, best_err = c, err
    return best


def process_palette(wad):
    pal = wad.get("PLAYPAL")
    if pal is None or len(pal) < GBAPAL_PALETTES * GBAPAL_COLOURS * 3:
        die("PLAYPAL missing or too short.")
    five = [[to5bit(GAMMATABLE[level][v]) for v in range(256)] for level in range(GBAPAL_GAMMA_LEVELS)]
    out = bytearray()
    for level in range(GBAPAL_GAMMA_LEVELS):
        f = five[level]
        for i in range(GBAPAL_PALETTES * GBAPAL_COLOURS):
            r, g, b = f[pal[i * 3]], f[pal[i * 3 + 1]], f[pal[i * 3 + 2]]
            out += struct.pack("<H", r | (g << 5) | (b << 10))
    wad.lumps = [l for l in wad.lumps if not l[0].startswith("PLAYPAL")]
    wad.append("GBAPAL", out)


# ---------------------------------------------------------------------------
# Levels
# ---------------------------------------------------------------------------

def texture_num_for_name(wad):
    """GetTextureNumForName as a lookup: the first texture of a name, else 0."""
    names = {}
    n = 0
    for lname in ("TEXTURE1", "TEXTURE2"):
        d = wad.get(lname)
        if d is None:
            continue
        for raw, _ in read_textures(d):
            names.setdefault(raw[:8].split(b"\0")[0], n)
            n += 1

    def lookup(raw):
        return names.get(raw[:8].split(b"\0")[0].upper(), 0)
    return lookup


def check_level_memory(wad, idx):
    things = len(wad.lumps[idx + ML_THINGS][1]) // 10
    sectors = len(wad.lumps[idx + ML_SECTORS][1]) // 26
    need = things * 100 + sectors * 42
    if need > LEVEL_MEMORY_LIMIT:
        warn(f"{wad.lumps[idx][0]}: its {things} things and {sectors} sectors need {need // 1024} KB of RAM, "
             f"more than the {LEVEL_MEMORY_LIMIT // 1024} KB the xBuddy can spare. It may run out of memory.")
    return need


def process_level(wad, idx, texnum):
    mapname = wad.lumps[idx][0]
    L = wad.lumps

    # VERTEXES -> fixed point (only used below: lines and segs carry their own)
    raw_v = L[idx + ML_VERTEXES][1]
    if not raw_v:
        die(f"{mapname}: no VERTEXES")
    verts = [struct.unpack_from("<hh", raw_v, 4 * i) for i in range(len(raw_v) // 4)]
    nverts = len(verts)

    # LINEDEFS -> line_t
    raw_l = L[idx + ML_LINEDEFS][1]
    nlines = len(raw_l) // 14
    if nlines >= NO_INDEX:
        die(f"{mapname}: {nlines} lines, the engine supports at most {NO_INDEX - 1}.")
    nsides_raw = len(L[idx + ML_SIDEDEFS][1]) // 30
    lines = []
    for i in range(nlines):
        v1, v2, flags, special, tag, s0, s1 = struct.unpack_from("<HHHhhHH", raw_l, 14 * i)
        if v1 >= nverts or v2 >= nverts:
            die(f"{mapname}: line {i} uses a vertex the map doesn't have. The map is damaged.")
        for s in (s0, s1):
            if s != NO_INDEX and s >= nsides_raw:
                die(f"{mapname}: line {i} uses sidedef {s}, but the map has {nsides_raw}. The map is damaged.")
        x1, y1 = verts[v1]
        x2, y2 = verts[v2]
        dx, dy = x2 - x1, y2 - y1
        if dx != s16(dx) or dy != s16(dy):
            die(f"{mapname}: line {i} is too long (dx {dx}, dy {dy}).")
        if flags & ML_TWOSIDED and s1 == NO_INDEX:
            warn(f"{mapname}: line {i} is two-sided but has no back side. Made one-sided.")
            flags &= ~ML_TWOSIDED
        lines.append({"v1": (x1, y1), "v2": (x2, y2), "dx": dx, "dy": dy,
                      "bbox": (max(y1, y2), min(y1, y2), min(x1, x2), max(x1, x2)),
                      "side": [s0, s1], "flags": flags, "special": special, "tag": tag, "lineno": i})

    # SEGS -> seg_t
    raw_sides = L[idx + ML_SIDEDEFS][1]
    if not raw_sides:
        die(f"{mapname}: no SIDEDEFS")

    def side_sector(s):
        return struct.unpack_from("<h", raw_sides, 30 * s + 28)[0] & 0xFFFF

    raw_s = L[idx + ML_SEGS][1]
    segs = []
    for i in range(len(raw_s) // 12):
        v1, v2, angle, linedef, side, offset = struct.unpack_from("<HHhHhh", raw_s, 12 * i)
        if v1 >= nverts or v2 >= nverts or linedef >= nlines or (side & 0xFFFF) > 1:
            die(f"{mapname}: seg {i} uses vertexes, a line or a side the map doesn't have. The map is damaged.")
        ld = lines[linedef]
        sidenum = ld["side"][side]
        front = side_sector(sidenum) if sidenum != NO_INDEX else NO_INDEX
        back = NO_INDEX
        if ld["flags"] & ML_TWOSIDED and ld["side"][side ^ 1] != NO_INDEX:
            back = side_sector(ld["side"][side ^ 1])
        segs.append({"v1": verts[v1], "v2": verts[v2], "offset": offset, "angle": angle & 0xFFFF,
                     "side": sidenum, "line": linedef, "front": front, "back": back})

    # SIDEDEFS -> sidedef_t, texture numbers, merged where read only
    nsectors = len(L[idx + ML_SECTORS][1]) // 26
    conv = []
    for i in range(nsides_raw):
        o = 30 * i
        xoff, yoff = struct.unpack_from("<hh", raw_sides, o)
        top, bottom, mid = texnum(raw_sides[o + 4:o + 12]), texnum(raw_sides[o + 12:o + 20]), texnum(raw_sides[o + 20:o + 28])
        sector, = struct.unpack_from("<h", raw_sides, o + 28)
        if (sector & 0xFFFF) >= nsectors:
            warn(f"{mapname}: sidedef {i} has out-of-range sector {sector & 0xFFFF}. Using sector 0.")
            sector = 0
        conv.append(struct.pack("<hhhhhh", xoff, yoff, s16(top), s16(bottom), s16(mid), sector))
    remap = [NO_INDEX] * nsides_raw
    new_sides = []
    for ln in lines:
        s = ln["side"][0]
        if ln["special"] and s < nsides_raw and remap[s] == NO_INDEX:
            remap[s] = len(new_sides)
            new_sides.append(conv[s])
    merged = {}
    for i in range(nsides_raw):
        if remap[i] != NO_INDEX:
            continue
        key = conv[i]
        if key in merged:
            remap[i] = merged[key]
        else:
            remap[i] = len(new_sides)
            merged[key] = remap[i]
            new_sides.append(conv[i])
    for ln in lines:
        for k in (0, 1):
            if ln["side"][k] < nsides_raw:
                ln["side"][k] = remap[ln["side"][k]]
    for sg in segs:
        if sg["side"] < nsides_raw:
            sg["side"] = remap[sg["side"]]

    line_bytes = b"".join(struct.pack("<hhhhhhhhhhHHHhhH", *ln["v1"], *ln["v2"], ln["dx"], ln["dy"], *ln["bbox"],
                                      ln["side"][0], ln["side"][1], ln["flags"], ln["special"], ln["tag"], ln["lineno"])
                          for ln in lines)
    seg_bytes = b"".join(struct.pack("<hhhhhHHHHH", *sg["v1"], *sg["v2"], sg["offset"], sg["angle"], sg["side"],
                                     sg["line"], sg["front"], sg["back"]) for sg in segs)
    side_bytes = b"".join(new_sides)
    L[idx + ML_LINEDEFS][1] = line_bytes
    L[idx + ML_SEGS][1] = seg_bytes
    L[idx + ML_SIDEDEFS][1] = side_bytes

    # BLOCKMAP: lists without the leading 0, stored once, tails shared
    bml = L[idx + ML_BLOCKMAP][1]
    if len(bml) >= 8:
        words = len(bml) // 2
        old = struct.unpack_from(f"<{words}H", bml, 0)
        cells_n = old[2] * old[3]
        if 4 + cells_n <= words:
            cells = []
            for c in range(cells_n):
                pos = old[4 + c]
                if pos < words and old[pos] != 0xFFFF:
                    pos += 1
                lst = []
                while pos < words and old[pos] != 0xFFFF:
                    lst.append(old[pos])
                    pos += 1
                cells.append(tuple(lst))
            new = list(old[:4]) + [0] * cells_n
            placed = {}
            for lst in sorted(cells, key=lambda l: (-len(l), l)):
                if lst in placed:
                    continue
                start = len(new)
                new.extend(lst)
                new.append(0xFFFF)
                for i in range(len(lst) + 1):
                    placed.setdefault(lst[i:], start + i)
            if len(new) > 0x10000:
                warn(f"{mapname}: BLOCKMAP needs {len(new)} words, offsets only reach 65536. Left unchanged.")
            else:
                for c in range(cells_n):
                    new[4 + c] = placed[cells[c]]
                L[idx + ML_BLOCKMAP][1] = struct.pack(f"<{len(new)}H", *new)

    # REJECT: all zero rejects nothing, so the engine can skip it
    rej = L[idx + ML_REJECT][1]
    if rej and rej.count(0) == len(rej):
        L[idx + ML_REJECT][1] = b""

    # SECTORS: flat names in upper case
    sec = bytearray(L[idx + ML_SECTORS][1])
    for i in range(nsectors):
        for o in (4, 12):
            for c in range(8):
                ch = sec[26 * i + o + c]
                if not ch:
                    break
                sec[26 * i + o + c] = ord(chr(ch).upper()) if ch < 128 else ch
    L[idx + ML_SECTORS][1] = bytes(sec)

    # SECLINES after BLOCKMAP: each sector's lines, as P_GroupLines made them
    nsides = len(new_sides)
    side_sec = [struct.unpack_from("<h", s, 10)[0] & 0xFFFF for s in new_sides]
    ss = L[idx + ML_SSECTORS][1]
    for i in range(len(ss) // 4):
        first, = struct.unpack_from("<H", ss, 4 * i + 2)
        if first >= len(segs) or segs[first]["front"] >= nsectors:
            warn(f"{mapname}: subsector {i} is a part of no sector.")
    sec_lines = [[] for _ in range(nsectors)]
    for i, ln in enumerate(lines):
        s0, s1 = ln["side"]
        if s0 >= nsides:
            warn(f"{mapname}: line {i} has no front side.")
            continue
        front = side_sec[s0]
        sec_lines[front].append(i)
        if s1 < nsides and side_sec[s1] != front:
            sec_lines[side_sec[s1]].append(i)
    starts, nums = [], []
    for lst in sec_lines:
        starts.append(len(nums))
        nums.extend(lst)
    starts.append(len(nums))
    seclines = struct.pack(f"<{len(starts)}I", *starts) + struct.pack(f"<{len(nums)}H", *nums)
    L.insert(idx + ML_SECLINES, ["SECLINES", seclines])

    del L[idx + ML_VERTEXES]


# ---------------------------------------------------------------------------
# KeepUsedLumps
# ---------------------------------------------------------------------------

def keep_used_lumps(wad, deh):
    flat_marker = re.compile(r"^F[F0-9]?_(START|END)$")
    sprite_marker = re.compile(r"^S[S0-9]?_(START|END)$")
    names = used_lump_names()
    sprite_set = set(SPRITE_NAMES)
    maps = map_names(wad)

    class Namespace:
        def __init__(self):
            self.lumps = []
            self.index = {}

        def add(self, lump, name):
            if name in self.index:
                self.lumps[self.index[name]] = lump
            else:
                self.index[name] = len(self.lumps)
                self.lumps.append(lump)

    flats, sprites = Namespace(), Namespace()
    used_flats = set(FLAT_NAMES)
    texts = deh["texts"]
    for t in range(deh["finale_flats"][0], deh["finale_flats"][1] + 1):
        used_flats.add(texts[t].decode("latin-1"))
    map_flats = {}
    kept = []
    removed = []
    last_index = {}
    for i, (name, _) in enumerate(wad.lumps):
        last_index[name] = i

    ns = None
    depth = 0
    i = 0
    L = wad.lumps
    while i < len(L):
        name, data = L[i]
        is_flat = bool(flat_marker.match(name))
        is_sprite = bool(sprite_marker.match(name))
        if is_flat or is_sprite:
            if name.endswith("_START"):
                ns = flats if is_flat else sprites
                depth += 1
            elif depth > 0:
                depth -= 1
                if depth == 0:
                    ns = None
            i += 1
            continue
        if ns is not None:
            ns.add([name, data], name)
            i += 1
            continue
        if name in maps:
            kept.append([name, data])
            seen = set()
            while i + 1 < len(L) and L[i + 1][0] in MAP_LUMP_NAMES and L[i + 1][0] not in seen:
                i += 1
                m = L[i]
                seen.add(m[0])
                kept.append(m)
                if m[0] == "SECTORS":
                    for s in range(len(m[1]) // 26):
                        for o in (4, 12):
                            flat = name8(m[1][26 * s + o:26 * s + o + 8])
                            used_flats.add(flat)
                            map_flats.setdefault(flat, name)
            i += 1
            continue
        if name in names and last_index[name] == i:
            kept.append([name, data])
        else:
            removed.append(name)
        i += 1

    missing = {f: m for f, m in map_flats.items() if f not in flats.index}
    if missing:
        die("The maps use flats that aren't in the WAD: " + ", ".join(f"{k} ({v})" for k, v in sorted(missing.items())))

    flat_used = [l[0] in used_flats for l in flats.lumps]
    for first_name, last_name in ANIM_FLATS:
        first, last = flats.index.get(first_name, -1), flats.index.get(last_name, -1)
        if first == -1 or last == -1:
            continue
        lo, hi = min(first, last), max(first, last)
        if any(flat_used[lo:hi + 1]):
            for k in range(lo, hi + 1):
                flat_used[k] = True

    kept.append(["F_START", b""])
    for k, l in enumerate(flats.lumps):
        (kept if flat_used[k] else removed).append(l if flat_used[k] else l[0])
    kept.append(["F_END", b""])
    kept.append(["S_START", b""])
    for l in sprites.lumps:
        if l[0][:4] in sprite_set:
            kept.append(l)
        else:
            removed.append(l[0])
    kept.append(["S_END", b""])
    wad.lumps = kept
    return removed


# ---------------------------------------------------------------------------

def size_report(wad, total):
    groups = {}
    ns = None
    maps = set(map_names(wad))
    in_map = False
    for name, data in wad.lumps:
        if name in ("F_START", "S_START"):
            ns = "flats" if name == "F_START" else "sprites"
            continue
        if name in ("F_END", "S_END"):
            ns = None
            continue
        if name in maps:
            in_map = True
            g = "maps"
        elif in_map and name in MAP_LUMP_NAMES:
            g = "maps"
        else:
            in_map = False
            if ns:
                g = ns
            elif name in ("TEXCOLS", "COLPOOL", "COLRUNS", "TEXTURE1", "TEXTURE2"):
                g = "wall textures"
            elif name.startswith("D_"):
                g = "music"
            elif name in ("TITLEPIC", "INTERPIC", "WIMAP0", "WIMAP1", "WIMAP2", "CREDIT", "HELP2", "VICTORY2",
                          "ENDPIC", "BOSSBACK", "BUNNYPIC"):
                g = "full-screen pictures"
            elif name.startswith("DEMO"):
                g = "demos"
            else:
                g = "other"
        groups[g] = groups.get(g, 0) + len(data)
    for g, n in sorted(groups.items(), key=lambda kv: -kv[1]):
        print(f"  {g:22s} {n / 1024:8.1f} KB")
    print(f"  {'WAD total':22s} {total / 1024:8.1f} KB (identical lumps stored once)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inwad")
    ap.add_argument("outwad")
    ap.add_argument("--tables", required=True, help="infotables.o (tools/gbawad/infotables.cpp, ARM)")
    ap.add_argument("--texts", required=True, help="texts.o (tools/gbawad/texts.c, ARM)")
    ap.add_argument("--gbawad", default=str(Path(__file__).parent / "gbawad" / "gbadoom.wad"),
                    help="GBADoom's extra lumps (default: tools/gbawad/gbadoom.wad)")
    args = ap.parse_args()

    wad = Wad.load(args.inwad)
    print(f"Loaded {args.inwad}.")
    wad.merge(Wad.load(args.gbawad), Path(args.gbawad).name)

    maps = map_names(wad)
    if not maps:
        die("no maps in the WAD")

    deh = process_dehacked(wad, elf_objects(args.tables), elf_objects(args.texts))
    remove_overridden_maps(wad)
    used, total = remove_unused_textures(wad, deh)
    print(f"Removed {total - used} unused textures, {used} left.")
    process_texture_columns(wad)
    process_music(wad)
    process_pages(wad)
    process_palette(wad)
    texnum = texture_num_for_name(wad)
    for m in maps:
        idx = wad.find(m)
        need = check_level_memory(wad, idx)
        process_level(wad, idx, texnum)
        print(f"{m}: processed, level memory {need / 1024:.0f} KB")
    removed = keep_used_lumps(wad, deh)
    print(f"Removed {len(removed)} unused lumps.")
    wad.append(DOOM_IWAD_VERSION_LUMP, struct.pack("<I", DOOM_IWAD_VERSION))

    out = wad.save()
    Path(args.outwad).write_bytes(out)
    print(f"Wrote {args.outwad}, {len(out)} bytes. Maps: {', '.join(maps)}")
    size_report(wad, len(out))


# Doom's gamma correction (gammatable in id's v_video.c), one row per gamma
# level, as GbaWadUtil applies it to PLAYPAL.
GAMMATABLE = [
    [
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
        33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64,
        65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96,
        97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128,
        128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159,
        160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191,
        192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223,
        224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255,
    ],
    [
        2, 4, 5, 7, 8, 10, 11, 12, 14, 15, 16, 18, 19, 20, 21, 23, 24, 25, 26, 27, 29, 30, 31, 32, 33, 34, 36, 37, 38, 39, 40, 41,
        42, 44, 45, 46, 47, 48, 49, 50, 51, 52, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 69, 70, 71, 72, 73, 74, 75, 76,
        77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108,
        109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139,
        140, 141, 142, 143, 144, 145, 146, 147, 148, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 163, 164, 165, 166, 167, 168, 169,
        170, 171, 172, 173, 174, 175, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 196, 196, 197, 198,
        199, 200, 201, 202, 203, 204, 205, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 214, 215, 216, 217, 218, 219, 220, 221, 222, 222, 223, 224, 225, 226, 227,
        228, 229, 230, 230, 231, 232, 233, 234, 235, 236, 237, 237, 238, 239, 240, 241, 242, 243, 244, 245, 245, 246, 247, 248, 249, 250, 251, 252, 252, 253, 254, 255,
    ],
    [
        4, 7, 9, 11, 13, 15, 17, 19, 21, 22, 24, 26, 27, 29, 30, 32, 33, 35, 36, 38, 39, 40, 42, 43, 45, 46, 47, 48, 50, 51, 52, 54,
        55, 56, 57, 59, 60, 61, 62, 63, 65, 66, 67, 68, 69, 70, 72, 73, 74, 75, 76, 77, 78, 79, 80, 82, 83, 84, 85, 86, 87, 88, 89, 90,
        91, 92, 93, 94, 95, 96, 97, 98, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 114, 115, 116, 117, 118, 119, 120, 121, 122,
        123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 144, 145, 146, 147, 148, 149, 150, 151, 152,
        153, 153, 154, 155, 156, 157, 158, 159, 160, 160, 161, 162, 163, 164, 165, 166, 166, 167, 168, 169, 170, 171, 172, 172, 173, 174, 175, 176, 177, 178, 178, 179,
        180, 181, 182, 183, 183, 184, 185, 186, 187, 188, 188, 189, 190, 191, 192, 193, 193, 194, 195, 196, 197, 197, 198, 199, 200, 201, 201, 202, 203, 204, 205, 206,
        206, 207, 208, 209, 210, 210, 211, 212, 213, 213, 214, 215, 216, 217, 217, 218, 219, 220, 221, 221, 222, 223, 224, 224, 225, 226, 227, 228, 228, 229, 230, 231,
        231, 232, 233, 234, 235, 235, 236, 237, 238, 238, 239, 240, 241, 241, 242, 243, 244, 244, 245, 246, 247, 247, 248, 249, 250, 251, 251, 252, 253, 254, 254, 255,
    ],
    [
        8, 12, 16, 19, 22, 24, 27, 29, 31, 34, 36, 38, 40, 41, 43, 45, 47, 49, 50, 52, 53, 55, 57, 58, 60, 61, 63, 64, 65, 67, 68, 70,
        71, 72, 74, 75, 76, 77, 79, 80, 81, 82, 84, 85, 86, 87, 88, 90, 91, 92, 93, 94, 95, 96, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107,
        108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 135, 136, 137, 138,
        139, 140, 141, 142, 143, 143, 144, 145, 146, 147, 148, 149, 150, 150, 151, 152, 153, 154, 155, 155, 156, 157, 158, 159, 160, 160, 161, 162, 163, 164, 165, 165,
        166, 167, 168, 169, 169, 170, 171, 172, 173, 173, 174, 175, 176, 176, 177, 178, 179, 180, 180, 181, 182, 183, 183, 184, 185, 186, 186, 187, 188, 189, 189, 190,
        191, 192, 192, 193, 194, 195, 195, 196, 197, 197, 198, 199, 200, 200, 201, 202, 202, 203, 204, 205, 205, 206, 207, 207, 208, 209, 210, 210, 211, 212, 212, 213,
        214, 214, 215, 216, 216, 217, 218, 219, 219, 220, 221, 221, 222, 223, 223, 224, 225, 225, 226, 227, 227, 228, 229, 229, 230, 231, 231, 232, 233, 233, 234, 235,
        235, 236, 237, 237, 238, 238, 239, 240, 240, 241, 242, 242, 243, 244, 244, 245, 246, 246, 247, 247, 248, 249, 249, 250, 251, 251, 252, 253, 253, 254, 254, 255,
    ],
    [
        16, 23, 28, 32, 36, 39, 42, 45, 48, 50, 53, 55, 57, 60, 62, 64, 66, 68, 69, 71, 73, 75, 76, 78, 80, 81, 83, 84, 86, 87, 89, 90,
        92, 93, 94, 96, 97, 98, 100, 101, 102, 103, 105, 106, 107, 108, 109, 110, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 128,
        128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 143, 144, 145, 146, 147, 148, 149, 150, 150, 151, 152, 153, 154, 155, 155, 156,
        157, 158, 159, 159, 160, 161, 162, 163, 163, 164, 165, 166, 166, 167, 168, 169, 169, 170, 171, 172, 172, 173, 174, 175, 175, 176, 177, 177, 178, 179, 180, 180,
        181, 182, 182, 183, 184, 184, 185, 186, 187, 187, 188, 189, 189, 190, 191, 191, 192, 193, 193, 194, 195, 195, 196, 196, 197, 198, 198, 199, 200, 200, 201, 202,
        202, 203, 203, 204, 205, 205, 206, 207, 207, 208, 208, 209, 210, 210, 211, 211, 212, 213, 213, 214, 214, 215, 216, 216, 217, 217, 218, 219, 219, 220, 220, 221,
        221, 222, 223, 223, 224, 224, 225, 225, 226, 227, 227, 228, 228, 229, 229, 230, 230, 231, 232, 232, 233, 233, 234, 234, 235, 235, 236, 236, 237, 237, 238, 239,
        239, 240, 240, 241, 241, 242, 242, 243, 243, 244, 244, 245, 245, 246, 246, 247, 247, 248, 248, 249, 249, 250, 250, 251, 251, 252, 252, 253, 254, 254, 255, 255,
    ],
]

if __name__ == "__main__":
    main()
