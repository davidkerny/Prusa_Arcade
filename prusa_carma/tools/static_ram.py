#!/usr/bin/env python3
"""Size report of the ARM probe (make arm-probe).

Usage: static_ram.py ELF NM

Prints flash and RAM use against the printer's limits, per part of the source tree (from the
linker map next to the ELF) and the biggest symbols. RAM = .data + .bss (static only: the
heap, the frame buffer, the depth buffer and the stack come on top).
"""
import collections
import os
import re
import subprocess
import sys

FLASH_LIMIT = 1919 * 1024          # behind the Prusa bootloader, see tools/arm_probe.ld
RAM_LIMIT = 192 * 1024 - 256 + 64 * 1024   # SRAM minus the bootloader's DXRAM, plus CCM


def sections(elf, nm):
    size = nm.replace('nm', 'size')
    out = subprocess.run([size, '-A', elf], capture_output=True, text=True, check=True).stdout
    sec = {}
    for line in out.splitlines():
        m = re.match(r'^(\.\S+)\s+(\d+)\s+(\d+)', line)
        if m:
            sec[m.group(1)] = int(m.group(2))
    return sec


def part_of(path):
    path = path.replace('\\', '/')
    m = re.search(r'build/arm/(.*)$', path)
    if not m:
        return 'libc/libgcc'
    p = m.group(1)
    for prefix, name in (('engine/brender/drivers/pentprim', 'BRender pentprim (rasteriser)'),
                         ('engine/brender/drivers/softrend', 'BRender softrend (geometry)'),
                         ('engine/brender/drivers/virtual_fb', 'BRender virtual_fb'),
                         ('engine/brender/x86emu', 'BRender x86emu'),
                         ('engine/brender/core', 'BRender core'),
                         ('engine/dethrace/DETHRACE', 'Dethrace game'),
                         ('engine/dethrace/S3', 'Dethrace S3 (sound)'),
                         ('engine/dethrace/harness', 'Dethrace harness'),
                         ('engine/inih', 'inih'),
                         ('port', 'port')):
        if p.startswith(prefix):
            return name
    return p


def map_parts(map_path):
    """Per part: bytes in text/rodata (flash), data (flash+RAM), bss (RAM)."""
    parts = collections.defaultdict(lambda: collections.Counter())
    text = open(map_path, errors='replace').read()
    start = text.find('Linker script and memory map')
    text = text[start:]
    # input section: name, then (maybe on the next line) address, size, file
    rx = re.compile(r'^ (\.(?:text|rodata|data|bss)[^\s]*|COMMON)\s*\n?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)', re.M)
    for m in rx.finditer(text):
        name, size, obj = m.group(1), int(m.group(3), 16), m.group(4)
        if size == 0:
            continue
        kind = 'bss' if name.startswith('.bss') or name == 'COMMON' else \
               'data' if name.startswith('.data') else 'flash'
        parts[part_of(obj)][kind] += size
    return parts


def symbols(elf, nm):
    out = subprocess.run([nm, '-S', '--size-sort', '-t', 'd', elf], capture_output=True, text=True,
                         check=True).stdout
    syms = []
    for line in out.splitlines():
        f = line.split()
        if len(f) == 4:
            syms.append((int(f[1]), f[2], f[3]))
    return syms


def main():
    elf, nm = sys.argv[1], sys.argv[2]
    sec = sections(elf, nm)
    flash = sum(sec.get(s, 0) for s in ('.text', '.rodata', '.ARM.exidx', '.ARM.extab', '.init_array', '.fini_array', '.data'))
    ram = sec.get('.data', 0) + sec.get('.bss', 0)
    print('ARM probe (%s)' % os.path.basename(elf))
    print('  flash: %8d B = %6.1f KB of %d KB (%.0f %%)  [.text %d, .rodata %d, .data init %d]' % (
        flash, flash / 1024, FLASH_LIMIT // 1024, 100.0 * flash / FLASH_LIMIT, sec.get('.text', 0),
        sec.get('.rodata', 0), sec.get('.data', 0)))
    print('  RAM  : %8d B = %6.1f KB of %d KB (%.0f %%)  [.data %d, .bss %d]  static only' % (
        ram, ram / 1024, RAM_LIMIT // 1024, 100.0 * ram / RAM_LIMIT, sec.get('.data', 0), sec.get('.bss', 0)))

    map_path = os.path.splitext(elf)[0] + '.map'
    if os.path.exists(map_path):
        print('\n  %-32s %10s %10s %10s %10s' % ('part', 'flash', '.data', '.bss', 'RAM'))
        parts = map_parts(map_path)
        for name, c in sorted(parts.items(), key=lambda kv: -(kv[1]['data'] + kv[1]['bss'])):
            print('  %-32s %10d %10d %10d %10d' % (name, c['flash'] + c['data'], c['data'], c['bss'], c['data'] + c['bss']))

    syms = symbols(elf, nm)
    ram_syms = [s for s in syms if s[1] in 'dDbB']
    print('\n  biggest RAM symbols (d = initialised, b = zeroed):')
    for size, t, name in sorted(ram_syms, reverse=True)[:40]:
        print('    %7d %s %s' % (size, t.lower(), name))
    flash_syms = [s for s in syms if s[1] in 'tTrR']
    print('\n  biggest flash symbols:')
    for size, t, name in sorted(flash_syms, reverse=True)[:25]:
        print('    %7d %s %s' % (size, t.lower(), name))


if __name__ == '__main__':
    main()
