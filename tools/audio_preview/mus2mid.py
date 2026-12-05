#!/usr/bin/env python3
"""Doom MUS lump -> type-0 MIDI (140 ticks/s: division 70 at the default 120 bpm).

Same conversion GbaWadUtil does for the engine, so the music player can be tested
on a PC without it. Usage:
  mus2mid.py doom1.wad D_E1M1 out.mid     (lump from a WAD)
  mus2mid.py song.mus out.mid             (raw MUS file)
"""
import struct
import sys
from pathlib import Path

CTRL = {1: 0, 2: 1, 3: 7, 4: 10, 5: 11, 6: 91, 7: 93, 8: 64, 9: 67}
SYS = {10: 120, 11: 123, 12: 126, 13: 127, 14: 121}


def lump_from_wad(path, name):
    d = Path(path).read_bytes()
    _, n, off = struct.unpack_from("<4sii", d, 0)
    for i in range(n):
        pos, size, nm = struct.unpack_from("<ii8s", d, off + 16 * i)
        if nm.rstrip(b"\0").decode("ascii", "replace").upper() == name.upper():
            return d[pos:pos + size]
    sys.exit(f"{name} not found in {path}")


def vlq(v):
    out = [v & 0x7F]
    v >>= 7
    while v:
        out.append(0x80 | (v & 0x7F))
        v >>= 7
    return bytes(reversed(out))


def mus2mid(mus):
    if mus[:4] != b"MUS\x1a":
        sys.exit("not a MUS lump")
    score_len, score_start = struct.unpack_from("<HH", mus, 4)
    p = score_start
    end = min(len(mus), score_start + score_len)
    trk = bytearray()
    trk += b"\x00\xff\x51\x03\x07\xa1\x20"  # tempo 500000 us / quarter
    delta = 0
    last_vol = [127] * 16

    def midi_ch(c):
        if c == 15:
            return 9
        return c + 1 if c >= 9 else c

    def emit(*b):
        nonlocal delta
        trk.extend(vlq(delta))
        trk.extend(bytes(b))
        delta = 0

    while p < end:
        desc = mus[p]
        p += 1
        last = desc & 0x80
        typ = (desc >> 4) & 7
        ch = midi_ch(desc & 0x0F)
        if typ == 0:
            emit(0x80 | ch, mus[p] & 0x7F, 0)
            p += 1
        elif typ == 1:
            b = mus[p]
            p += 1
            if b & 0x80:
                last_vol[ch] = mus[p] & 0x7F
                p += 1
            emit(0x90 | ch, b & 0x7F, last_vol[ch])
        elif typ == 2:
            bend = mus[p] * 64
            p += 1
            emit(0xE0 | ch, bend & 0x7F, (bend >> 7) & 0x7F)
        elif typ == 3:
            c = mus[p]
            p += 1
            if c in SYS:
                emit(0xB0 | ch, SYS[c], 0)
        elif typ == 4:
            c, v = mus[p], mus[p + 1] & 0x7F
            p += 2
            if c == 0:
                emit(0xC0 | ch, v)
            elif c in CTRL:
                emit(0xB0 | ch, CTRL[c], v)
        elif typ == 5:
            pass
        elif typ == 6:
            break
        else:
            p += 1
        if last:
            t = 0
            while True:
                b = mus[p]
                p += 1
                t = (t << 7) | (b & 0x7F)
                if not b & 0x80:
                    break
            delta += t
    trk += vlq(delta) + b"\xff\x2f\x00"
    return b"MThd" + struct.pack(">IHHH", 6, 0, 1, 70) + b"MTrk" + struct.pack(">I", len(trk)) + bytes(trk)


def main():
    if len(sys.argv) == 4:
        mus = lump_from_wad(sys.argv[1], sys.argv[2])
        out = sys.argv[3]
    elif len(sys.argv) == 3:
        mus = Path(sys.argv[1]).read_bytes()
        out = sys.argv[2]
    else:
        sys.exit(__doc__)
    Path(out).write_bytes(mus2mid(mus))


if __name__ == "__main__":
    main()
