#!/usr/bin/env python3
"""Builds small test tapes (TAP and TZX) with a BASIC loader and a machine code block.

The program draws a pattern, prints a message and beeps; the test runner checks the
screen afterwards. Usage: mktape.py OUTDIR
"""
import os
import struct
import sys

TOK = {"BORDER": 0xE7, "PAPER": 0xDA, "INK": 0xD9, "CLS": 0xFB, "PRINT": 0xF5, "AT": 0xAC,
       "LOAD": 0xEF, "CODE": 0xAF, "RANDOMIZE": 0xF9, "USR": 0xC0, "BEEP": 0xD7, "CLEAR": 0xFD}


def num(n):
    """Digits followed by the hidden 5-byte small integer form."""
    return str(n).encode() + bytes([0x0E, 0, 0, n & 0xFF, (n >> 8) & 0xFF, 0])


def line(no, parts):
    body = b""
    for p in parts:
        if isinstance(p, int):
            body += num(p)
        elif p.strip() in TOK:
            body += bytes([TOK[p.strip()]])
        else:
            body += p.encode()
    body += b"\r"
    return struct.pack(">H", no) + struct.pack("<H", len(body)) + body


def block(flag, data):
    b = bytes([flag]) + data
    x = 0
    for c in b:
        x ^= c
    return b + bytes([x])


def header(kind, name, length, p1, p2):
    return block(0, bytes([kind]) + name.ljust(10)[:10].encode() + struct.pack("<HHH", length, p1, p2))


def program():
    return (line(10, ["CLEAR ", 32767, ":", "BORDER ", 2, ":", "PAPER ", 6, ":", "INK ", 1, ":", "CLS "])
            + line(20, ["LOAD ", '""', "CODE "])
            + line(30, ["RANDOMIZE ", "USR ", 32768])
            + line(40, ["PRINT ", "AT ", 20, ",", 4, ';"AHOJ Z PRUSA MK4!"']))


def code():
    # fill the top third of the bitmap with 0xAA, then a short beep loop, then RET
    c = bytes([
        0x21, 0x00, 0x40,       # ld hl,0x4000
        0x11, 0x01, 0x40,       # ld de,0x4001
        0x01, 0xFF, 0x07,       # ld bc,0x07ff
        0x36, 0xAA,             # ld (hl),0xaa
        0xED, 0xB0,             # ldir
        0x06, 0x80,             # ld b,128      beep: 128 half periods
        0x3E, 0x10,             # l1: ld a,0x10
        0xD3, 0xFE,             # out (0xfe),a
        0x0E, 0x40,             # ld c,64
        0x0D,                   # l2: dec c
        0x20, 0xFD,             # jr nz,l2
        0xAF,                   # xor a
        0xD3, 0xFE,             # out (0xfe),a
        0x0E, 0x40,             # ld c,64
        0x0D,                   # l3: dec c
        0x20, 0xFD,             # jr nz,l3
        0x10, 0xEC,             # djnz l1
        0xC9,                   # ret
    ])
    return c + bytes(range(256)) * 8  # some bulk so loading takes a while


def blocks():
    prog = program()
    cd = code()
    return [
        header(0, "MK4TEST", len(prog), 10, len(prog)),
        block(0xFF, prog),
        header(3, "MK4CODE", len(cd), 32768, 32768),
        block(0xFF, cd),
    ]


def tap(bs):
    return b"".join(struct.pack("<H", len(b)) + b for b in bs)


def tzx(bs, turbo=False):
    out = b"ZXTape!\x1a\x01\x14"
    out += b"\x30" + bytes([9]) + b"MK4 test!"
    for b in bs:
        if turbo and b[0] == 0xFF and len(b) > 100:
            # standard timings in a 0x11 block (the trap must still accept it)
            out += b"\x11" + struct.pack("<HHHHHH", 2168, 667, 735, 855, 1710, 3223)
            out += bytes([8]) + struct.pack("<H", 1000) + struct.pack("<I", len(b))[:3] + b
        else:
            out += b"\x10" + struct.pack("<HH", 1000, len(b)) + b
    return out


if __name__ == "__main__":
    d = sys.argv[1]
    os.makedirs(d, exist_ok=True)
    bs = blocks()
    open(os.path.join(d, "mk4test.tap"), "wb").write(tap(bs))
    open(os.path.join(d, "mk4test.tzx"), "wb").write(tzx(bs))
    open(os.path.join(d, "mk4turbo.tzx"), "wb").write(tzx(bs, turbo=True))
    print("ok")
