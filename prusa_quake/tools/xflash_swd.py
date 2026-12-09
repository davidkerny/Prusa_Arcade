#!/usr/bin/env python3
"""Back up / restore / verify the xBuddy's 8 MB xFLASH (W25Q64) over ST-Link, through the
prusa_quake -xflash firmware's SWD mode (port/xbuddy/xb_main.c xdump_mode). See HANDOFF.md.

  uv venv && uv pip install pyocd
  .venv/bin/python tools/xflash_swd.py backup  build/quake-xbuddy-xflash.elf xflash.bin
  .venv/bin/python tools/xflash_swd.py verify  build/quake-xbuddy-xflash.elf xflash.bin
  .venv/bin/python tools/xflash_swd.py restore build/quake-xbuddy-xflash.elf xflash.bin

backup: whole chip 0x000000-0x7FFFFF. restore: only 0x043000-0x7FFFFF (the official littlefs;
the game never writes blocks 0-66), 4 KB blocks that differ, then verify. The printer must run
the -xflash bbf of the same build as the .elf (symbol addresses).
"""
import struct
import subprocess
import sys
import time

from pyocd.core.helpers import ConnectHelper

MAGIC = 0x504D4458
CHUNK = 16384


def sym(elf, name):
    out = subprocess.run(['arm-none-eabi-nm', elf], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3 and p[2] == name:
            return int(p[0], 16)
    sys.exit(f'{name} not in {elf}')


class Dev:
    def __init__(self, elf):
        self.xd = sym(elf, 'xdump')
        self.buf = sym(elf, 'textureCacheBuffer')
        self.s = ConnectHelper.session_with_chosen_probe(target_override='stm32f427xx', connect_mode='attach')
        self.s.open()
        self.t = self.s.board.target
        st = self.t.read32(self.xd + 16)
        if not st:   # not in dump mode yet: arm it and reset
            self.t.halt()
            self.t.write32(self.xd, MAGIC)
            self.t.reset()   # SYSRESETREQ: bootloader -> game -> dump mode
            for _ in range(200):
                time.sleep(0.1)
                if self.t.read32(self.xd + 16):
                    break
            else:
                sys.exit('the game did not enter SWD dump mode (is the -xflash bbf running?)')
        if self.t.read32(self.xd + 20) != 0:
            sys.exit('xFLASH chip not recognised (IDs), stop')

    def cmd(self, c, addr, length):
        st = self.t.read32(self.xd + 16)
        self.t.write32(self.xd + 8, addr)
        self.t.write32(self.xd + 12, length)
        self.t.write32(self.xd + 4, c)
        for _ in range(5000):
            if self.t.read32(self.xd + 16) != st:
                r = self.t.read32(self.xd + 20)
                if r:
                    sys.exit(f'command {c} at {addr:06x}: error {r:#x}')
                return
            time.sleep(0.002)
        sys.exit('timeout')

    def read(self, addr, length):
        self.cmd(1, addr, length)
        return bytes(self.t.read_memory_block8(self.buf, length))

    def write4k(self, addr, data):
        self.t.write_memory_block8(self.buf, list(data))
        self.cmd(2, addr, 4096)


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ('backup', 'verify', 'restore'):
        sys.exit(__doc__)
    op, elf, path = sys.argv[1:]
    d = Dev(elf)
    if op == 'backup':
        with open(path, 'wb') as f:
            for a in range(0, 0x800000, CHUNK):
                f.write(d.read(a, CHUNK))
                print(f'\r{a * 100 // 0x800000}%', end='', flush=True)
        print('\rbackup done')
        return
    img = open(path, 'rb').read()
    assert len(img) == 0x800000, 'not an 8 MB image'
    bad = 0
    for a in range(0x43000 if op == 'restore' else 0, 0x800000, 4096):
        cur = d.read(a, 4096)
        if cur != img[a:a + 4096]:
            if op == 'restore':
                d.write4k(a, img[a:a + 4096])
                if d.read(a, 4096) != img[a:a + 4096]:
                    sys.exit(f'block {a >> 12} does not verify after the write')
            bad += 1
        print(f'\r{a * 100 // 0x800000}%', end='', flush=True)
    print(f'\r{op}: {bad} blocks {"rewritten" if op == "restore" else "differ"}')
    sys.exit(1 if op == 'verify' and bad else 0)


if __name__ == '__main__':
    main()
