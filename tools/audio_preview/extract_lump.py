#!/usr/bin/env python3
"""Copy one lump out of a WAD: extract_lump.py doom1.wad DPPISTOL out.lmp"""
import struct
import sys
from pathlib import Path

wad, name, out = sys.argv[1], sys.argv[2].upper(), sys.argv[3]
data = Path(wad).read_bytes()
_, n, off = struct.unpack_from("<4sii", data, 0)
for i in range(n):
    pos, size, raw = struct.unpack_from("<ii8s", data, off + 16 * i)
    if raw.split(b"\0")[0].decode("ascii", "replace").upper() == name:
        Path(out).write_bytes(data[pos:pos + size])
        break
else:
    sys.exit(f"{name} not in {wad}")
