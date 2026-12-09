#!/usr/bin/env python3
"""Shrink Quake's pak0.pak to fit the printer's flash, before tools/pakconv converts it.

  python3 tools/pakprep.py <pak0.pak> <out.pak> [--keep-mip0] [--full-skins] [--full-frames] [--half-skins]
  (PAK0XF.PAK for the -xflash builds: --full-frames --half-skins)

- sound/*: dropped (the printer has a beeper; port/snd_beep.c maps sound names to beeps).
- maps/*.bsp: the largest mip level (mip 0) of every texture is dropped, except the turbulent
  ones ("*water", "*lava", ...), which Quake always draws from mip 0. The engine draws from
  mip 1 at most (d_minmip 1): textures at half resolution, 1/4 of the bytes.
- progs/*.mdl: skins at 1/2 (weapons in the hand, v_*) or 1/4 resolution (the rest); models
  with more than 16 frames (monsters, player): every second frame of each animation a copy of
  the one before (pakconv stores it once): half the frame data, 5 animation steps per second.
- gfx.wad: lumps reordered, status bar pictures first (all but WAD_LATER), so that the port
  copies them to flash as one piece at start (port/data_port.c: up to the first WAD_LATER lump).
- everything else unchanged.
The output is a normal pak; tools/pakconv then makes the MCU layout of it.
"""
import struct
import sys

LUMP_TEXTURES = 2


def read_pak(path):
    d = open(path, 'rb').read()
    ident, off, ln = struct.unpack('<4sii', d[:12])
    assert ident == b'PACK', 'not a pak'
    files = []
    for i in range(ln // 64):
        n, o, s = struct.unpack('<56sii', d[off + i * 64:off + i * 64 + 64])
        files.append((n.split(b'\0')[0].decode(), d[o:o + s]))
    return files


def write_pak(path, files):
    data = b''
    dirent = b''
    pos = 12
    for name, body in files:
        dirent += struct.pack('<56sii', name.encode(), pos, len(body))
        data += body
        pos += len(body)
    open(path, 'wb').write(struct.pack('<4sii', b'PACK', pos, len(dirent)) + data + dirent)


def strip_mip0(lump):
    """Texture lump without mip 0 (offsets[0] = offsets[1]), turbulent textures kept whole."""
    n = struct.unpack('<i', lump[:4])[0]
    offs = struct.unpack('<%di' % n, lump[4:4 + 4 * n])
    out = bytearray(struct.pack('<i', n) + b'\0' * 4 * n)
    newoffs = []
    for o in offs:
        if o < 0:
            newoffs.append(-1)
            continue
        while len(out) % 4:
            out += b'\0'
        newoffs.append(len(out))
        name, w, h = struct.unpack('<16sII', lump[o:o + 24])
        m = struct.unpack('<4I', lump[o + 24:o + 40])
        sizes = [(w >> k) * (h >> k) for k in range(4)]
        if name.startswith(b'*'):
            mips = [lump[o + m[k]:o + m[k] + sizes[k]] for k in range(4)]
            mo = [40, 40 + sizes[0], 40 + sizes[0] + sizes[1], 40 + sizes[0] + sizes[1] + sizes[2]]
        else:
            mips = [lump[o + m[k]:o + m[k] + sizes[k]] for k in range(1, 4)]
            mo = [40, 40, 40 + sizes[1], 40 + sizes[1] + sizes[2]]
        out += struct.pack('<16sII4I', name, w, h, *mo) + b''.join(mips)
    struct.pack_into('<%di' % n, out, 4, *newoffs)
    return bytes(out)


def shrink_bsp(body):
    version = struct.unpack('<i', body[:4])[0]
    lumps = [struct.unpack('<ii', body[4 + 8 * i:12 + 8 * i]) for i in range(15)]
    datas = [body[o:o + l] for o, l in lumps]
    datas[LUMP_TEXTURES] = strip_mip0(datas[LUMP_TEXTURES]) if datas[LUMP_TEXTURES] else b''
    # same lump order as in the file
    order = sorted(range(15), key=lambda i: lumps[i][0])
    out = bytearray(4 + 15 * 8)
    table = [None] * 15
    for i in order:
        while len(out) % 4:
            out += b'\0'
        table[i] = (len(out), len(datas[i]))
        out += datas[i]
    struct.pack_into('<i', out, 0, version)
    for i in range(15):
        struct.pack_into('<ii', out, 4 + 8 * i, *table[i])
    return bytes(out)


def shrink_mdl(body, f=2):
    """Skins at 1/f resolution: every f-th pixel and row, texture coordinates divided by f."""
    hdr = bytearray(body[:84])
    numskins, sw, sh, numverts = struct.unpack('<4i', body[48:64])
    nw, nh = sw // f, sh // f
    nw -= nw % 4                       # tools/pakconv wants a multiple of 4
    if nw < 4 or nh < 1:
        return body
    struct.pack_into('<ii', hdr, 52, nw, nh)
    out = bytearray(hdr)
    p = 84
    for _ in range(numskins):
        t = struct.unpack('<i', body[p:p + 4])[0]
        out += body[p:p + 4]
        p += 4
        groups = 1
        if t != 0:   # skin group: count, intervals, then the skins
            groups = struct.unpack('<i', body[p:p + 4])[0]
            out += body[p:p + 4 + 4 * groups]
            p += 4 + 4 * groups
        for _ in range(groups):
            skin = body[p:p + sw * sh]
            p += sw * sh
            o = f // 2   # the middle texel of each f x f block
            out += b''.join(bytes(skin[(f * y + o) * sw + f * x + o] for x in range(nw)) for y in range(nh))
    for _ in range(numverts):
        onseam, s, t = struct.unpack('<3i', body[p:p + 12])
        out += struct.pack('<3i', onseam, s // f, t // f)
        p += 12
    out += body[p:]
    return bytes(out)


def frame_step(body):
    """Half the animation frames: in every animation (frames named <name><number>) each second
    frame becomes a copy of the one before; tools/pakconv stores a copy only once. Monsters
    animate at 5 instead of 10 frames per second; only single frames (not groups)."""
    numskins, sw, sh, numverts, numtris, numframes = struct.unpack('<6i', body[48:72])
    p = 84
    for _ in range(numskins):
        t = struct.unpack('<i', body[p:p + 4])[0]
        p += 4
        groups = 1
        if t != 0:
            groups = struct.unpack('<i', body[p:p + 4])[0]
            p += 4 + 4 * groups
        p += groups * sw * sh
    p += numverts * 12 + numtris * 16
    out = bytearray(body)
    fsize = 4 + 8 + 16 + 4 * numverts   # type, bboxmin+max, name, vertices
    prev_name, prev_pos, count = None, None, 0
    for _ in range(numframes):
        t = struct.unpack('<i', body[p:p + 4])[0]
        if t != 0:   # group: leave it, skip it
            n = struct.unpack('<i', body[p + 4:p + 8])[0]
            p += 4 + 4 + 8 + 4 * n + n * (8 + 16 + 4 * numverts)
            prev_name = None
            continue
        name = body[p + 12:p + 28].split(b'\0')[0].rstrip(b'0123456789')
        if name == prev_name:
            count += 1
            if count % 2:   # 2nd, 4th ... frame of the animation: copy of the one before
                out[p + 4:p + fsize] = body[prev_pos + 4:prev_pos + fsize]
                out[p + 12:p + 28] = body[p + 12:p + 28]   # keep its name
        else:
            count = 0
        prev_name, prev_pos = name, p
        p += fsize
    assert p == len(body), 'mdl frame walk'
    return bytes(out)


WAD_LATER = ('CONCHARS', 'SCOREBAR', 'BACKTILE', 'RAM', 'NET', 'TURTLE')   # CONCHARS first


def order_wad(body):
    """Status bar pictures first, then WAD_LATER (CONCHARS first of these), directory last."""
    n, dofs = struct.unpack('<ii', body[4:12])
    lumps = []
    for i in range(n):
        e = body[dofs + i * 32:dofs + i * 32 + 32]
        pos, disk = struct.unpack('<ii', e[:8])
        name = e[16:32].split(b'\0')[0].decode()
        lumps.append((name in WAD_LATER, WAD_LATER.index(name) if name in WAD_LATER else 0, i, e, body[pos:pos + disk]))
    data, dir_ = bytearray(), bytearray()
    for _, _, _, e, d in sorted(lumps, key=lambda x: x[:3]):
        pad = (-len(data)) % 4
        data += bytes(pad)
        dir_ += struct.pack('<i', 12 + len(data)) + e[4:]
        data += d
    data += bytes((-len(data)) % 4)
    return body[:4] + struct.pack('<ii', n, 12 + len(data)) + bytes(data) + bytes(dir_)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    keep_mip0 = '--keep-mip0' in sys.argv
    full_skins = '--full-skins' in sys.argv
    full_frames = '--full-frames' in sys.argv   # -xflash builds (PAK0XF.PAK)
    half_skins = '--half-skins' in sys.argv
    files = []
    for name, body in read_pak(args[0]):
        if name.startswith('sound/'):
            continue
        if name.startswith('maps/') and name.endswith('.bsp') and not keep_mip0:
            body = shrink_bsp(body)
        elif name == 'gfx.wad':
            body = order_wad(body)
        elif name.endswith('.mdl'):
            numframes = struct.unpack('<i', body[68:72])[0]
            if numframes > 16 and not full_frames:   # monsters, the player: not weapons or items
                body = frame_step(body)
            if not full_skins:   # weapons in the hand: half size, the rest a quarter
                body = shrink_mdl(body, 2 if name.startswith('progs/v_') or half_skins else 4)
        files.append((name, body))
    write_pak(args[1], files)


if __name__ == '__main__':
    main()
