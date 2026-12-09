#!/usr/bin/env python3
"""The data pack of one firmware image: tools/duke_pack.py + the flash cache from tools/cachegen.

next-hack's engine builds tables and level data in "internal flash" at run time. The
firmware only compares them with a precomputed image (it never writes flash), recorded by
the very same ELF under qemu-arm (port/xb_main.c, entry xb_cachegen_entry) playing
tools/cachegen.txt, at the addresses the printer will have: right after the pack, which
right follows the image. So the pack's size (the tiles, by tools/tiles.txt priority) is
what the image and the cache leave of the 1919 KB:

  1. pack with a guessed cache size, record the cache under qemu,
  2. if the cache size differs: repack with the exact budget, record again,
  3. append the cache, then play the script again in verify mode (as the printer: every
     store must match the recorded cache), and the --verify scripts (level end, death, the
     sector tour of tools/host_test).

  make_data.py --elf build/duke-xbuddy.elf --grp DUKE3D.GRP --map E1L1 --out build/xbuddy-data.pack
               [--qemu qemu-arm-static] [--objcopy arm-none-eabi-objcopy] [--nm arm-none-eabi-nm]
               [--verify tools/host_test/eol.txt ...]
"""
import argparse
import os
import subprocess
import sys

import duke_pack

FLASH_ORIGIN = 0x08020200
FLASH_SIZE = 1919 * 1024
MARGIN = 64  # alignment slack
HERE = os.path.dirname(os.path.abspath(__file__))


def symbols(nm, elf):
    out = {}
    for line in subprocess.run([nm, elf], check=True, capture_output=True, text=True).stdout.splitlines():
        f = line.split()
        if len(f) == 3:
            out[f[2]] = int(f[0], 16)
    return out


def cachegen(a, cg_elf, pack, mode, work, script=os.path.join(HERE, "cachegen.txt")):
    name = os.path.splitext(os.path.basename(script))[0]
    log = os.path.join(work, f"{name}-{mode}.log")
    out = work if name == "cachegen" else os.path.join(work, name)
    os.makedirs(out, exist_ok=True)
    with open(log, "w") as f:
        r = subprocess.run([a.qemu, cg_elf, pack, script, out, mode], stdout=f, stderr=subprocess.STDOUT)
    lines = open(log).read().splitlines()
    tail = lines[-3:]
    if r.returncode or not any("end of script" in t for t in tail):
        sys.exit(f"{name} {mode} failed (exit {r.returncode}), {log}:\n  " + "\n  ".join(tail))
    print(f"  {name} {mode}: " + " / ".join([t for t in lines if t.startswith("tour: ") and not t.startswith("tour: sector ")]
                                            + [t for t in tail if t.startswith("cachegen:")]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--elf", required=True)
    ap.add_argument("--grp", required=True)
    ap.add_argument("--map", default="E1L1")
    ap.add_argument("--out", required=True)
    ap.add_argument("--qemu", default="qemu-arm-static")
    ap.add_argument("--objcopy", default="arm-none-eabi-objcopy")
    ap.add_argument("--nm", default="arm-none-eabi-nm")
    ap.add_argument("--verify", nargs="*", default=[], help="more scripts to play in verify mode")
    a = ap.parse_args()

    work = os.path.splitext(a.out)[0] + ".work"
    os.makedirs(work, exist_ok=True)
    syms = symbols(a.nm, a.elf)
    code = syms["duke_data"] - FLASH_ORIGIN
    cg_elf = os.path.join(work, "cachegen.elf")
    subprocess.run([a.objcopy, f"--set-start=0x{syms['xb_cachegen_entry'] | 1:x}", a.elf, cg_elf], check=True)

    pack0 = os.path.join(work, "data-nocache.pack")
    cache = os.path.join(work, "cache.bin")
    cache_size, budget = 310 * 1024, None
    for attempt in range(3):
        new_budget = FLASH_SIZE - code - cache_size - MARGIN
        if budget is not None and new_budget == budget:
            break
        budget = new_budget
        print(f"{a.out}: image {code} B, flash cache {'~' if attempt == 0 else ''}{cache_size} B "
              f"-> pack budget {budget} B")
        size = duke_pack.make_pack(argparse.Namespace(
            grp=a.grp, out=pack0, maps=a.map, tiers=duke_pack.TIERS, budget=budget, tiles=None,
            files=None, raw_tiles=None, only_needed_files=True))
        cachegen(a, cg_elf, pack0, "record", work)
        cache_size = os.path.getsize(cache)
    total = code + (size + 3) // 4 * 4 + cache_size
    if total > FLASH_SIZE:
        sys.exit(f"{a.out}: {total} B do not fit the {FLASH_SIZE} B of flash")
    duke_pack.add_cache(pack0, cache, a.out)
    cachegen(a, cg_elf, a.out, "verify", work)
    for script in a.verify:
        cachegen(a, cg_elf, a.out, "verify", work, script)
    print(f"{a.out}: image {code} B + pack {size} B + flash cache {cache_size} B = {total} B "
          f"of {FLASH_SIZE} B ({FLASH_SIZE - total} B free)")


if __name__ == "__main__":
    main()
