#!/usr/bin/env python3
"""The printer's RAM budget from a make snapshot-check run (MEETINGS.md, the RAM budget).

  python3 tools/emu/ram_budget.py [OUT_DIR]   (default build/snapcheck)

Reads what snapshot_check.sh left in OUT_DIR: the placement profile (alloc.profile) with the PC
run's allocation log (pc-lomem/run.log: "alloc", "free", "write freeze" lines), the split
emulated build's map (emu/carma.map) and the protected restores' "stack" lines, and prints one
line per part and the sum against the STM32F427's 192 KB SRAM + 64 KB CCM:

- game heap at the race start: the blocks the profile keeps in RAM ('R'), without the PC test's
  screens (pixel blocks of 60 000 B and more: its 320x200 back screen and depth buffer; the
  printer has its own 3D buffers, counted below);
- allocated in the race: the peak of what the race allocates after the freeze and has not freed;
- written static variables: .data and .bss in RAM of the game (Dethrace, BRender) and the C
  library, without the PC test's own (port/: allocation statistics, harness);
- 3D buffers: 8-bit colour and 16-bit depth at the window size (192x120, Kerny; VIEW=WxH);
- stack: the deepest of the restores' "stack" lines + 2 KB for the board's interrupts;
- board layer: the render demo's platform/ statics (1.1 KB) and TinyUSB's host (2.0 KB);
the limit is 255.75 KB.
"""
import os
import re
import sys

LIMIT = 261888  # 255.75 KB: 192 KB SRAM + 64 KB CCM less the 256 B the bootloader keeps (HANDOFF.md)
BOARD = 1119 + 2028  # build/fw/demo-xbuddy.map: platform/*.o; TinyUSB (usbh, hcd_dwc2, hid_host, hub, tusb)
IRQ = 2048


def heap(out):
    prof = open(os.path.join(out, "alloc.profile"), "rb").read()
    cls, size, live, peak, now = {}, {}, {}, 0, 0
    frozen = False
    with open(os.path.join(out, "pc-lomem", "run.log"), errors="replace") as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == "alloc" and len(p) == 4:
                seq = int(p[1])
                if not frozen:
                    cls[seq], size[seq] = p[2], int(p[3])
                else:
                    live[seq] = int(p[3])
                    now += live[seq]
                    peak = max(peak, now)
            elif p[0] == "free" and len(p) == 2 and frozen:
                now -= live.pop(int(p[1]), 0)
            elif p[0] == "write" and len(p) > 1 and p[1] == "freeze":
                frozen = True
    ram = 0
    for seq in range(1, len(prof) + 1):
        if chr(prof[seq - 1]) == "R" and not (cls.get(seq) == "BR_MEMORY_PIXELS" and size.get(seq, 0) >= 60000):
            ram += size.get(seq, 0)
    return ram, peak


def statics(out):
    lines = open(os.path.join(out, "emu", "carma.map"), errors="replace").read().split("\n")
    i = next(k for k, l in enumerate(lines) if l.startswith("Linker script and memory map"))
    cur, game, libs, harness = None, 0, 0, 0
    while i < len(lines):
        l = lines[i]
        m = re.match(r"^(\.[\w.]+)\s", l) or re.match(r"^(\.[\w.]+)$", l)
        if m:
            cur = m.group(1)
        got = None
        m = re.match(r"^ (\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)", l)
        if m:
            got = m.groups()[1:]
        else:
            m2 = re.match(r"^ (\.[\w.*]+)$", l)
            if m2 and i + 1 < len(lines):
                m3 = re.match(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)", lines[i + 1])
                if m3:
                    got = m3.groups()
                    i += 1
        if got and cur in (".data", ".bss"):
            addr, sz, obj = int(got[0], 16), int(got[1], 16), got[2]
            if sz and 0x20000000 <= addr < 0x24000000:
                if "/port/" in obj:
                    harness += sz
                elif "/dethrace/" in obj or "/brender/" in obj:
                    game += sz
                else:
                    libs += sz
        i += 1
    return game, libs, harness


def stack(out):
    deepest = 0
    for d in os.listdir(out):
        if d.endswith("-restored"):
            try:
                for line in open(os.path.join(out, d, "run.log"), errors="replace"):
                    m = re.match(r"stack: (\d+) B", line)
                    if m:
                        deepest = max(deepest, int(m.group(1)))
            except OSError:
                pass
    return deepest


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "build/snapcheck"
    w, h = map(int, os.environ.get("VIEW", "192x120").split("x"))
    ram, inrace = heap(out)
    game, libs, harness = statics(out)
    st = stack(out)
    parts = [
        ("game heap at the race start", ram),
        ("allocated in the race (peak)", inrace),
        ("written statics: game", game),
        ("written statics: C library", libs),
        ("3D buffers %dx%d (8-bit colour, 16-bit depth)" % (w, h), w * h * 3),
        ("stack (%d B measured + interrupts)" % st, st + IRQ),
        ("board layer (display, touch, knob, LEDs, sound; USB host)", BOARD),
    ]
    total = sum(v for _, v in parts)
    for name, v in parts:
        print("ram budget: %-58s %7d B %6.1f KB" % (name, v, v / 1024))
    print("ram budget: %-58s %7d B %6.1f KB (the PC test's own statics left out: %d B)" % (
        "sum", total, total / 1024, harness))
    print("ram budget: %s by %.1f KB against 255.75 KB (192 KB SRAM + 64 KB CCM, less 256 B)" % (
        "over" if total > LIMIT else "under", abs(total - LIMIT) / 1024))
    return 0


if __name__ == "__main__":
    sys.exit(main())
