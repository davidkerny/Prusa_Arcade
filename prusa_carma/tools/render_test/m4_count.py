#!/usr/bin/env python3
"""Count the instructions the M4 build of the render test executes per frame, under qemu-arm.

qemu-arm's log (-d in_asm,exec,nochain) names every translated block (its code bytes) and
every execution of one. This script streams that log (it is gigabytes: never stored), takes
the instructions of each block from objdump of the same ELF and adds them up between the
test's carma_frame_mark(1) and carma_frame_mark(0) calls (render_test.c), i.e. one
BrZbSceneRender() per frame, the code the printer runs (same compiler, flags, newlib-nano).

Cycles are a rough estimate for the Cortex-M4: one per instruction, one more per load (an
LDR takes 2, back-to-back loads pipeline, so this is a bit high), one more per executed
block (a block ends at a branch: 1 cycle not taken, 2-4 taken). Flash wait states are left
out (the ART accelerator's cache holds the inner loops). Compare versions of the code with
the instruction count; take the milliseconds as +-30 %.

  python3 tools/render_test/m4_count.py build/m4-render/render_test [frames] [scene]
    (make m4-count; RENDER_SCENE=<name> limits the run to one scene)
"""
import collections
import os
import re
import subprocess
import sys
import tempfile

MHZ = 168


def objdump_table(elf, objdump):
    """address -> (mnemonic, size in bytes) for every instruction of the ELF's code."""
    out = subprocess.run([objdump, "-d", elf], check=True, capture_output=True, text=True).stdout
    table = {}
    line_re = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{4}\s?)+)\s+(\S+)")
    for line in out.splitlines():
        m = line_re.match(line)
        if not m:
            continue
        addr = int(m.group(1), 16)
        hexes = m.group(2).split()
        size = 2 * len(hexes)  # Thumb: one or two halfwords
        table[addr] = (m.group(3), size)
    return table


def is_load(mn):
    mn = mn.split(".")[0]
    return mn.startswith(("ldr", "ldm", "pop", "vldr", "vldm", "vpop"))


def is_store(mn):
    mn = mn.split(".")[0]
    return mn.startswith(("str", "stm", "push", "vstr", "vstm", "vpush"))


def block_stats(table, addr, size):
    """(instructions, loads, stores) of the block of `size` bytes at `addr`."""
    n = loads = stores = 0
    a, end = addr, addr + size
    while a < end:
        ins = table.get(a)
        if ins is None:  # not in objdump's listing (should not happen): count a halfword
            n += 1
            a += 2
            continue
        mn, sz = ins
        n += 1
        loads += is_load(mn)
        stores += is_store(mn)
        a += sz
    return n, loads, stores


def main():
    elf = sys.argv[1]
    frames = sys.argv[2] if len(sys.argv) > 2 else "2"
    scene = sys.argv[3] if len(sys.argv) > 3 else None
    cross = os.environ.get("CROSS", "arm-none-eabi-")
    qemu = os.environ.get("QEMU_ARM", "qemu-arm")
    table = objdump_table(elf, cross + "objdump")
    nm = subprocess.run([cross + "nm", elf], check=True, capture_output=True, text=True).stdout
    mark = None
    for line in nm.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == "carma_frame_mark":
            mark = int(parts[0], 16) & ~1
    if mark is None:
        sys.exit("m4_count: no carma_frame_mark in " + elf)

    env = dict(os.environ)
    if scene:
        env["RENDER_SCENE"] = scene
    out = tempfile.TemporaryFile(mode="w+")
    proc = subprocess.Popen([qemu, "-d", "in_asm,exec,nochain", elf, "-", frames, "nodev"],
                            stdout=out, stderr=subprocess.PIPE, env=env, text=True, bufsize=1 << 20)
    blocks = {}  # guest pc -> (insns, loads, stores) of its latest translation
    pending_pc = None
    pending_size = 0
    after_in = False
    counting = False
    cur = [0, 0, 0, 0]  # insns, loads, stores, blocks
    per_func = collections.Counter()
    per_block = collections.Counter()  # executions per block (M4COUNT_BLOCKS=n prints the top n)
    intervals = []
    for line in proc.stderr:
        c = line[0]
        if c == "O" and line.startswith("OBJD-T:"):  # a block's code bytes (qemu without
            pending_size += len(line[7:].strip()) // 2  # capstone): 32 a line, as many lines as needed
            continue
        if pending_pc is not None and pending_size:  # the block's last OBJD-T line was the one before
            blocks[pending_pc] = block_stats(table, pending_pc, pending_size)
            pending_pc = None
        if c == "T":  # Trace 0: 0x7f.. [flags/pc/../..] func
            i = line.index("[")
            j = line.index("/", i)
            k = line.index("/", j + 1)
            pc = int(line[j + 1:k], 16)
            if pc == mark:
                if counting:
                    intervals.append(tuple(cur))
                    cur = [0, 0, 0, 0]
                counting = not counting
                continue
            if counting:
                st = blocks.get(pc)
                if st is None:
                    continue
                cur[0] += st[0]
                cur[1] += st[1]
                cur[2] += st[2]
                cur[3] += 1
                per_func[line[line.index("]", k) + 2:].strip()] += st[0]
                per_block[pc] += 1
            after_in = False
        elif c == "I" and line.startswith("IN:"):  # a block was translated
            after_in = True
            pending_size = 0
        elif c == "0" and after_in and line.startswith("0x"):  # its address
            pending_pc = int(line.split(":")[0], 16)
            pending_size = 0
            after_in = False
        else:
            after_in = False
    proc.wait()
    out.seek(0)
    frame_lines = [l.split() for l in out if l.startswith("frame ")]
    if len(frame_lines) != len(intervals):
        print("m4_count: %d frames printed, %d counted" % (len(frame_lines), len(intervals)))
    per_scene = collections.OrderedDict()
    for fl, iv in zip(frame_lines, intervals):
        per_scene.setdefault(fl[1], []).append(iv)
    print("%-16s %12s %10s %10s %10s %9s" % ("scene", "insns/frame", "loads", "stores", "blocks", "est. ms"))
    for name, ivs in per_scene.items():
        n = len(ivs)
        ins, ld, st, bl = (sum(v[i] for v in ivs) / n for i in range(4))
        cycles = ins + ld + bl
        print("m4count %-16s %12.0f %10.0f %10.0f %10.0f %9.2f" % (name, ins, ld, st, bl, cycles / (MHZ * 1000.0)))
    nblocks = int(os.environ.get("M4COUNT_BLOCKS", "0"))
    if nblocks:
        ranked = sorted(per_block.items(), key=lambda kv: -kv[1] * blocks[kv[0]][0])
        print("hottest blocks (address, executions, instructions each, loads, stores):")
        for pc, n in ranked[:nblocks]:
            st = blocks[pc]
            print("m4block 0x%08x %10d %3d %3d %3d" % (pc, n, st[0], st[1], st[2]))
    total = sum(per_func.values()) or 1
    print("hottest functions (all counted frames):")
    for fn, n in per_func.most_common(15):
        print("m4func %-44s %5.1f %%" % (fn[:44], 100.0 * n / total))


if __name__ == "__main__":
    main()
