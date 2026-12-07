#!/usr/bin/env python3
"""Wolfenstein 3D game data -> one packed file for the printer's flash.

Reads the original data files of a released version (shareware WL1, full WL6) from a
folder and writes what the engine needs, in a form it can use straight from flash:

  walls and sprites   VSWAP pages as they are (64x64 wall pages, sprites as posts); the
                      digitized sounds are dropped (the speaker is a beeper)
  maps                the two used planes, compressed as in GAMEMAPS (Carmack + RLEW); the
                      engine expands them into RAM when a level starts
  pictures            Huffman compressed as in VGAGRAPH; the engine decodes them while
                      drawing, straight into the frame buffer
  fonts, tiles, texts, demos, palettes, the picture table
                      decompressed (the engine reads them at random)
  sound effects       the PC speaker versions (AUDIOT), as tone indices at 140 Hz for the
                      speaker's player (../platform/xbuddy/audio.c, the format of Doom's DP lumps)
  music               the AdLib songs (AUDIOT, OPL2 register writes at 700 Hz) turned into
                      type-0 MIDI notes for the same player (one square wave, highest note)

Layout (little endian, every entry 4-byte aligned):
  "W3DPACK1", u32 format version, u32 variant flags, u32 section count (8),
  u32 offset of each section; a section is u32 count + count x (u32 offset, u32 length),
  offsets from the start of the pack.

  python3 tools/wolf_data.py DATA_DIR out.pack --flags out-flags.txt [--music on|off]
      [--maps 0-59] [--report]

Prints a size report (KB per kind) and writes the compiler flags for the data's version
(the engine's chunk numbers differ between shareware and full versions).
"""
import argparse
import math
import struct
import sys
from pathlib import Path

PACK_MAGIC = b"W3DPACK1"
PACK_VERSION = 1

SEC_INFO, SEC_PAGES, SEC_MAPS, SEC_GFX, SEC_GFXDICT, SEC_SOUNDS, SEC_MUSIC, SEC_NAMES = range(8)
NUM_SECTIONS = 8

NUMSOUNDS = 87          # audiowl6.h LASTSOUND, the same for WL1 and WL6
STARTMUSIC = 3 * NUMSOUNDS
NUMMAPS = 60            # id_ca.h NUMMAPS (WL6: 6 episodes x 10)
MAPAREA = 64 * 64

# Variant flags (bit) -> compiler flags (engine/version.h with VERSIONALREADYCHOSEN)
VARIANTS = {
    # name: (flags bit, chunks in VGAHEAD, compiler flags)
    "wl1": (1, 156, "-DCARMACIZED -DUPLOAD"),            # shareware 1.4: gfxv_apo.h
    "wl6": (2, 149, "-DCARMACIZED -DGOODTIMES"),         # full 1.4 GT/id/Activision: gfxv_wl6.h
    "wl6apo": (4, 156, "-DCARMACIZED"),                  # full 1.4 Apogee: gfxv_apo.h
}


def find(folder: Path, name: str) -> Path:
    for p in folder.iterdir():
        if p.name.lower() == name.lower():
            return p
    raise SystemExit(f"wolf_data: {name} not found in {folder}")


def u16(b, o):
    return b[o] | (b[o + 1] << 8)


# --- decompression (the formats of id_ca.c) ---------------------------------------------

def huff_expand(src: bytes, length: int, dictionary) -> bytes:
    out = bytearray()
    head = 254
    node = head
    for byte in src:
        for bit in range(8):
            v = dictionary[node][1 if (byte >> bit) & 1 else 0]
            if v < 256:
                out.append(v)
                node = head
                if len(out) >= length:
                    return bytes(out)
            else:
                node = v - 256
    if len(out) < length:
        raise SystemExit("wolf_data: Huffman data ends early")
    return bytes(out)


def carmack_expand(src: bytes, length: int) -> list:
    """-> list of words (length in bytes, as the map header says)"""
    out = []
    n = length // 2
    i = 0
    while len(out) < n:
        ch = u16(src, i)
        i += 2
        hi = ch >> 8
        if hi in (0xA7, 0xA8):
            count = ch & 0xFF
            if not count:
                out.append(ch | src[i])
                i += 1
            elif hi == 0xA7:
                off = src[i]
                i += 1
                start = len(out) - off
                for k in range(count):
                    out.append(out[start + k])
            else:
                off = u16(src, i)
                i += 2
                for k in range(count):
                    out.append(out[off + k])
        else:
            out.append(ch)
    return out[:n]


def rlew_expand(words, tag, count):
    out = []
    i = 0
    while len(out) < count:
        w = words[i]
        i += 1
        if w == tag:
            n, v = words[i], words[i + 1]
            i += 2
            out.extend([v] * n)
        else:
            out.append(w)
    return out[:count]


# --- sound -------------------------------------------------------------------------------

def pc_sound_to_dp(chunk: bytes):
    """Wolf PC speaker sound -> (priority, DP lump: u16 0, u16 n, n tone indices).
    A Wolf sample v plays 1193181 / (v * 60) Hz; a DP index i plays 175 * 2^((i-1)/24) Hz."""
    if len(chunk) < 7:
        return 0, b""
    length = struct.unpack_from("<I", chunk, 0)[0]
    prio = u16(chunk, 4)
    data = chunk[6:6 + length]
    out = bytearray()
    for v in data:
        if v == 0:
            out.append(0)
            continue
        f = 1193181.0 / (v * 60.0)
        i = int(round(24 * math.log2(f / 175.0))) + 1
        out.append(min(127, max(1, i)))
    return prio, struct.pack("<HH", 0, len(out)) + bytes(out)


def vlq(n):
    b = [n & 0x7F]
    n >>= 7
    while n:
        b.append(0x80 | (n & 0x7F))
        n >>= 7
    return bytes(reversed(b))


MUSIC_SHIFT = -12  # semitones: the player adds 24 (the speaker can't do bass); Wolf's songs
                   # sit higher than Doom's, so they sound one octave up in the end


def imf_to_midi(chunk: bytes) -> bytes:
    """AdLib song (u16 length, then (u8 reg, u8 val, u16 delay) at 700 Hz) -> type-0 MIDI,
    one MIDI channel per OPL channel, a note for every key-on."""
    if len(chunk) < 2:
        return b""
    length = u16(chunk, 0)
    data = chunk[2:2 + length]
    regs = [0] * 256
    playing = [None] * 9           # MIDI note per OPL channel
    events = []                    # (tick, bytes)
    t = 0
    for k in range(0, len(data) - 3, 4):
        reg, val, delay = data[k], data[k + 1], u16(data, k + 2)
        if 0xB0 <= reg <= 0xB8 or 0xA0 <= reg <= 0xA8:
            ch = reg & 0x0F
            old_on = regs[0xB0 + ch] & 0x20
            regs[reg] = val
            on = regs[0xB0 + ch] & 0x20
            fnum = regs[0xA0 + ch] | ((regs[0xB0 + ch] & 3) << 8)
            block = (regs[0xB0 + ch] >> 2) & 7
            note = None
            if on and fnum:
                f = fnum * 49716.0 / (1 << (20 - block))
                note = int(round(69 + 12 * math.log2(f / 440.0))) + MUSIC_SHIFT
                note = min(127, max(0, note))
            if playing[ch] is not None and (not on or note != playing[ch] or (on and not old_on)):
                events.append((t, bytes([0x80 | ch, playing[ch], 0])))
                playing[ch] = None
            if on and note is not None and playing[ch] is None:
                events.append((t, bytes([0x90 | ch, note, 100])))
                playing[ch] = note
        else:
            regs[reg] = val
        t += delay
    for ch in range(9):
        if playing[ch] is not None:
            events.append((t, bytes([0x80 | ch, playing[ch], 0])))
    track = bytearray(b"\x00\xFF\x51\x03" + (1000000).to_bytes(3, "big"))  # 1 s per quarter
    last = 0
    for tick, ev in events:
        track += vlq(tick - last) + ev
        last = tick
    track += vlq(max(0, t - last)) + b"\xFF\x2F\x00"
    # division 700: one tick = 1/700 s, Wolf's AdLib rate
    return b"MThd" + struct.pack(">IHHH", 6, 0, 1, 700) + b"MTrk" + struct.pack(">I", len(track)) + bytes(track)


# --- reading the data --------------------------------------------------------------------

def read_all(folder: Path, ext: str, args):
    rep = {}
    # VSWAP
    v = find(folder, f"VSWAP.{ext}").read_bytes()
    nchunks, sprstart, sndstart = struct.unpack_from("<HHH", v, 0)
    offs = list(struct.unpack_from(f"<{nchunks}I", v, 6))
    lens = list(struct.unpack_from(f"<{nchunks}H", v, 6 + 4 * nchunks))
    pages = []
    for i in range(sndstart):
        if not offs[i]:
            pages.append(b"")
            continue
        size = 4096 if i < sprstart else lens[i]
        pages.append(v[offs[i]:offs[i] + size])
    rep["walls"] = sum(len(p) for p in pages[:sprstart])
    rep["sprites"] = sum(len(p) for p in pages[sprstart:])
    rep["dropped: digitized sounds"] = sum(lens[sndstart:])

    # maps
    mh = find(folder, f"MAPHEAD.{ext}").read_bytes()
    rlewtag = u16(mh, 0)
    hoffs = struct.unpack_from("<100i", mh, 2)
    gm = find(folder, f"GAMEMAPS.{ext}").read_bytes()
    keep = set(range(NUMMAPS))
    if args.maps:
        keep = set()
        for part in args.maps.split(","):
            a, _, b = part.partition("-")
            keep.update(range(int(a), int(b or a) + 1))
    maps = []
    names = []
    for i in range(NUMMAPS):
        o = hoffs[i]
        if o <= 0 or i not in keep:
            maps.append(b"")
            continue
        p = struct.unpack_from("<3i3H2H", gm, o)
        starts, plens, w, h = p[0:3], p[3:6], p[6], p[7]
        name = gm[o + 22:o + 38].split(b"\0")[0]
        if (w, h) != (64, 64):
            raise SystemExit(f"wolf_data: map {i} is {w}x{h}, not 64x64")
        planes = []
        for pl in (0, 1):
            comp = gm[starts[pl]:starts[pl] + plens[pl]]
            explen = u16(comp, 0)
            words = carmack_expand(comp[2:], explen)       # RLEW data, first word = size
            full = rlew_expand(words[1:], rlewtag, MAPAREA)   # check it expands
            assert len(full) == MAPAREA
            planes.append(comp + bytes(len(comp) & 1))     # as in GAMEMAPS: Carmack + RLEW
        entry = struct.pack("<HH16sII", w, h, name, len(planes[0]), len(planes[1])) + planes[0] + planes[1]
        maps.append(entry)
        names.append((i, name.decode("ascii", "replace")))
    rep["maps"] = sum(len(m) for m in maps)

    # graphics
    vh = find(folder, f"VGAHEAD.{ext}").read_bytes()
    nstarts = len(vh) // 3
    starts = []
    for i in range(nstarts):
        val = vh[3 * i] | (vh[3 * i + 1] << 8) | (vh[3 * i + 2] << 16)
        starts.append(-1 if val == 0xFFFFFF else val)
    nchunks_gfx = nstarts - 1
    variant = None
    if ext.upper() == "WL1":
        variant = "wl1"
    elif nchunks_gfx == 149:
        variant = "wl6"
    elif nchunks_gfx == 156:
        variant = "wl6apo"
    else:
        raise SystemExit(f"wolf_data: VGAHEAD has {nchunks_gfx} chunks, a version this port doesn't know")
    vd = find(folder, f"VGADICT.{ext}").read_bytes()
    dictionary = [struct.unpack_from("<HH", vd, 4 * k) for k in range(255)]
    vg = find(folder, f"VGAGRAPH.{ext}").read_bytes()

    def chunk_bytes(c):
        if starts[c] < 0:
            return None
        n = c + 1
        while starts[n] < 0:
            n += 1
        return vg[starts[c]:starts[n]]

    structpic = chunk_bytes(0)
    pictable_len = struct.unpack_from("<I", structpic, 0)[0]
    pictable = huff_expand(structpic[4:], pictable_len, dictionary)
    npics = pictable_len // 4
    startpics, starttile8 = 3, 3 + npics
    gfx = []
    rep["pictures (Huffman)"] = 0
    rep["fonts, tiles, texts, demos"] = 0
    for c in range(nchunks_gfx):
        raw = chunk_bytes(c)
        if raw is None:
            gfx.append(b"")
            continue
        if c == 0:
            data = pictable
        elif startpics <= c < starttile8:
            data = raw                        # u32 expanded length + Huffman bytes
            explen = struct.unpack_from("<I", raw, 0)[0]
            w, h = struct.unpack_from("<hh", pictable, 4 * (c - startpics))
            assert explen == w * h, (c, explen, w, h)
            rep["pictures (Huffman)"] += len(data)
            gfx.append(data)
            continue
        elif c == starttile8:
            data = huff_expand(raw, 64 * 35 if variant != "wl6" else 64 * 35, dictionary)
        else:
            explen = struct.unpack_from("<I", raw, 0)[0]
            data = huff_expand(raw[4:], explen, dictionary)
        rep["fonts, tiles, texts, demos"] += len(data)
        gfx.append(data)

    # audio
    ah = find(folder, f"AUDIOHED.{ext}").read_bytes()
    aoffs = struct.unpack(f"<{len(ah) // 4}I", ah)
    at = find(folder, f"AUDIOT.{ext}").read_bytes()
    achunks = [at[aoffs[i]:aoffs[i + 1]] for i in range(len(aoffs) - 1)]
    sounds = []
    for i in range(NUMSOUNDS):
        prio, dp = pc_sound_to_dp(achunks[i])
        sounds.append(struct.pack("<HH", prio, 0) + dp if dp else b"")
    rep["sound effects (PC speaker)"] = sum(len(s) for s in sounds)
    music = []
    for i in range(STARTMUSIC, len(achunks)):
        music.append(imf_to_midi(achunks[i]) if args.music == "on" else b"")
    rep["music"] = sum(len(m) for m in music)

    info = struct.pack("<HHHHI", sndstart, sprstart, sndstart, rlewtag, VARIANTS[variant][0])
    sections = [[info], pages, maps, gfx, [vd], sounds, music,
                [("\n".join(f"{i} {n}" for i, n in names) + "\n").encode()]]
    return variant, sections, rep, names


def write_pack(sections) -> bytes:
    hdr = len(PACK_MAGIC) + 12 + 4 * NUM_SECTIONS
    out = bytearray(hdr)
    secoffs = []
    for sec in sections:
        while len(out) % 4:
            out.append(0)
        secoffs.append(len(out))
        table_at = len(out)
        out += bytes(4 + 8 * len(sec))
        struct.pack_into("<I", out, table_at, len(sec))
        for k, data in enumerate(sec):
            while len(out) % 4:
                out.append(0)
            off = len(out) if data else 0
            out += data
            struct.pack_into("<II", out, table_at + 4 + 8 * k, off, len(data))
    while len(out) % 4:
        out.append(0)
    struct.pack_into(f"<8sIII{NUM_SECTIONS}I", out, 0, PACK_MAGIC, PACK_VERSION, 0, NUM_SECTIONS, *secoffs)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("data", type=Path, help="folder with the original files (VSWAP.WL1 ...)")
    ap.add_argument("out", type=Path)
    ap.add_argument("--flags", type=Path, help="write the engine's compiler flags here")
    ap.add_argument("--music", choices=("on", "off"), default="on")
    ap.add_argument("--maps", help="map numbers to keep, e.g. 0-9 or 0-9,20-29 (default: all)")
    ap.add_argument("--ext", help="file extension (default: WL6, else WL1, whichever is there)")
    args = ap.parse_args()
    ext = args.ext
    if not ext:
        lower = {p.name.lower() for p in args.data.iterdir()}
        ext = next((e for e in ("WL6", "WL1") if f"vswap.{e.lower()}" in lower), None)
        if not ext:
            raise SystemExit(f"wolf_data: no VSWAP.WL6 or VSWAP.WL1 in {args.data}")
    variant, sections, rep, names = read_all(args.data, ext, args)
    pack = write_pack(sections)
    args.out.write_bytes(pack)
    if args.flags:
        args.flags.write_text(VARIANTS[variant][2] + "\n")
    print(f"wolf_data: {ext} ({variant}), {len(names)} maps: " + ", ".join(n for _, n in names))
    for k, v in rep.items():
        print(f"  {k:28s} {v / 1024:8.1f} KB")
    print(f"  {'pack total':28s} {len(pack) / 1024:8.1f} KB")


if __name__ == "__main__":
    main()
