#!/usr/bin/env python3
"""Converts a 48K .sna into .z80 files (v1 compressed, v3 compressed and uncompressed),
so the test runner can check the .z80 loader against a known good snapshot.

  mkz80.py IN.sna OUTDIR
"""
import os
import struct
import sys


def compress(data, v1=False):
    out = bytearray()
    i = 0
    n = len(data)
    while i < n:
        b = data[i]
        run = 1
        while i + run < n and data[i + run] == b and run < 255:
            run += 1
        if run >= 5 or (b == 0xED and run >= 2):
            out += bytes([0xED, 0xED, run, b])
            i += run
        elif b == 0xED:
            # a single ED: the next byte must not start a block, write it plainly
            out.append(0xED)
            i += 1
            if i < n:
                out.append(data[i])
                i += 1
        else:
            out.append(b)
            i += 1
    if v1:
        out += b"\x00\xED\xED\x00"
    return bytes(out)


def from_sna(sna):
    h = sna[:27]
    mem = bytearray(sna[27:27 + 49152])
    i, = h[0:1]
    hl2, de2, bc2, af2 = struct.unpack("<HHHH", h[1:9])
    hl, de, bc, iy, ix = struct.unpack("<HHHHH", h[9:19])
    iff2, r = h[19], h[20]
    af, sp = struct.unpack("<HH", h[21:25])
    im, border = h[25], h[26]
    pc = mem[sp - 0x4000] | (mem[sp - 0x4000 + 1] << 8)
    sp = (sp + 2) & 0xFFFF
    a, f = af >> 8, af & 0xFF
    a2, f2 = af2 >> 8, af2 & 0xFF
    regs = dict(a=a, f=f, bc=bc, hl=hl, pc=pc, sp=sp, i=i, r=r, de=de, bc2=bc2, de2=de2, hl2=hl2,
                a2=a2, f2=f2, iy=iy, ix=ix, iff1=(iff2 >> 2) & 1, iff2=(iff2 >> 2) & 1, im=im, border=border)
    return regs, bytes(mem)


def header(g, pc, compressed):
    flags = (g["r"] >> 7) | (g["border"] << 1) | (0x20 if compressed else 0)
    return struct.pack("<BBHHHHBBBHHHHBBHHBBB", g["a"], g["f"], g["bc"], g["hl"], pc, g["sp"], g["i"],
                       g["r"] & 0x7F, flags, g["de"], g["bc2"], g["de2"], g["hl2"], g["a2"], g["f2"],
                       g["iy"], g["ix"], g["iff1"], g["iff2"], g["im"] & 3)


def v1(g, mem):
    return header(g, g["pc"], True) + compress(mem, v1=True)


def v3(g, mem, packed=True):
    ext = struct.pack("<HBBBB", g["pc"], 0, 0, 0, 0) + bytes(16) + bytes(54 - 2 - 4 - 16)
    out = header(g, 0, False) + struct.pack("<H", 54) + ext
    for page, off in ((8, 0x0000), (4, 0x4000), (5, 0x8000)):
        block = mem[off:off + 0x4000]
        if packed:
            c = compress(block)
            out += struct.pack("<HB", len(c), page) + c
        else:
            out += struct.pack("<HB", 0xFFFF, page) + block
    return out


if __name__ == "__main__":
    g, mem = from_sna(open(sys.argv[1], "rb").read())
    d = sys.argv[2]
    os.makedirs(d, exist_ok=True)
    open(os.path.join(d, "snap_v1.z80"), "wb").write(v1(g, mem))
    open(os.path.join(d, "snap_v3.z80"), "wb").write(v3(g, mem))
    open(os.path.join(d, "snap_v3raw.z80"), "wb").write(v3(g, mem, packed=False))
    print("ok")
