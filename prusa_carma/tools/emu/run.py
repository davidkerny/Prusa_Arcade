#!/usr/bin/env python3
"""Run build/emu/carma.elf (make emu) on an emulated Cortex-M4F (Unicorn).

  python3 tools/emu/run.py build/emu/carma.elf [--count-frames A-B] -- ARGS...

ARGS are the program's command line, as for build/host/carmahost (--dir, --script, --shots, game
options). The ELF is loaded segment by segment at its run addresses into a 16 MB flash at
0x08000000 and a 64 MB RAM at 0x20000000; newlib's ARM semihosting calls (bkpt 0xab: open, read,
write, seek, flen, close, istty, clock, time, errno, command line, heap info, exit) are served
from here, with the game's names opened case-insensitively, relative to a working directory of
the program's own, plus operations of this project's (port/os_host.c, port/emu_posix.c):
0x100-0x102 list a directory (regular files), 0x103 chdir, 0x104 getcwd. Writes go only to
files the program creates itself (the PC test's screenshots; the game's own writes are refused
before they get here, port/os_host.c).

--count-frames A-B counts the M4 instructions of each frame from A to B (a frame ends when the
PC test presents it: next_frame in port/plat_host.c) with a block hook and capstone, on only
for those frames (Python per block: ~1 minute a frame), and prints "m4frame N instructions"
lines, then the average and the functions that took them ("m4func" lines). --callers F,G,...
adds the callers of those functions in the same frames ("m4caller F CALLER calls" lines).

Needs the unicorn package (pip install unicorn; capstone for --count-frames).
"""
import os
import struct
import subprocess
import sys
import time

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_BLOCK
from unicorn import UcError, UC_HOOK_MEM_UNMAPPED
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_PC, UC_ARM_REG_SP
from unicorn.arm_const import UC_ARM_REG_LR, UC_CPU_ARM_CORTEX_M4

FLASH, FLASH_SIZE = 0x08000000, 16 << 20
RAM, RAM_SIZE = 0x20000000, 64 << 20
CCM, CCM_SIZE = 0x10000000, 64 << 10
STACK_SIZE = 256 << 10


def elf_segments(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:4] == b"\x7fELF" and data[4] == 1, "ELF32 expected"
    entry, phoff = struct.unpack_from("<II", data, 24)
    phentsize, phnum = struct.unpack_from("<HH", data, 42)
    segs = []
    for i in range(phnum):
        p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align = \
            struct.unpack_from("<8I", data, phoff + i * phentsize)
        if p_type == 1:  # PT_LOAD
            segs.append((p_vaddr, data[p_offset:p_offset + p_filesz], p_memsz))
    return entry, segs


def symbols(path):
    out = subprocess.run(["arm-none-eabi-nm", path], capture_output=True, text=True, check=True).stdout
    syms = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    return syms


def bkpt_sites(path):
    out = subprocess.run(["arm-none-eabi-objdump", "-d", path], capture_output=True, text=True,
                         check=True).stdout
    sites = []
    for line in out.splitlines():
        if "bkpt" in line and "0x00ab" in line:
            sites.append(int(line.split(":")[0].strip(), 16))
    return sites


class Semihost:
    MODES = ["r", "rb", "r+", "r+b", "w", "wb", "w+", "w+b", "a", "ab", "a+", "a+b"]

    def __init__(self, uc, argv):
        self.uc = uc
        self.cmdline = " ".join(argv)
        self.files = {}
        self.next_handle = 3
        self.dirs = {}
        self.cwd = os.getcwd()
        self.errno = 0
        self.exit_code = None
        self.start = time.time()

    def word(self, addr, n=1):
        return struct.unpack("<%dI" % n, self.uc.mem_read(addr, 4 * n))

    def string(self, addr, length):
        return bytes(self.uc.mem_read(addr, length)).decode("latin-1")

    def resolve(self, name):
        path = name if os.path.isabs(name) else os.path.join(self.cwd, name)
        if os.path.exists(path):
            return path
        # case-insensitive, component by component (the game asks for DOS names)
        parts = os.path.normpath(path).split(os.sep)
        cur = os.sep if path.startswith(os.sep) else ""
        for part in parts:
            if part in ("", "."):
                continue
            cand = os.path.join(cur, part)
            if not os.path.exists(cand) and os.path.isdir(cur or "."):
                low = part.lower()
                for e in os.listdir(cur or "."):
                    if e.lower() == low:
                        cand = os.path.join(cur, e)
                        break
            cur = cand
        return cur

    def call(self, op, arg):
        if op == 0x01:  # SYS_OPEN {name, mode, length}
            name_p, mode, length = self.word(arg, 3)
            name = self.string(name_p, length)
            if name == ":tt":
                return 1 if mode < 4 else 2
            m = self.MODES[mode]
            path = self.resolve(name) if m[0] == "r" else (
                name if os.path.isabs(name) else os.path.join(self.cwd, name))
            try:
                f = open(path, m if "b" in m else m + "b")
            except OSError as e:
                self.errno = e.errno or 2
                return -1
            h = self.next_handle
            self.next_handle += 1
            self.files[h] = f
            return h
        if op == 0x02:  # SYS_CLOSE {handle}
            (h,) = self.word(arg)
            f = self.files.pop(h, None)
            if f:
                f.close()
            return 0
        if op == 0x03:  # SYS_WRITEC {char}
            sys.stdout.buffer.write(bytes(self.uc.mem_read(arg, 1)))
            return 0
        if op == 0x04:  # SYS_WRITE0 (zero-terminated)
            out = bytearray()
            while True:
                c = self.uc.mem_read(arg + len(out), 1)
                if c == b"\0":
                    break
                out += c
            sys.stdout.buffer.write(bytes(out))
            return 0
        if op == 0x05:  # SYS_WRITE {handle, buffer, length} -> bytes not written
            h, buf, length = self.word(arg, 3)
            data = bytes(self.uc.mem_read(buf, length))
            if h in (1, 2):
                sys.stdout.buffer.write(data)
                sys.stdout.buffer.flush()
                return 0
            f = self.files.get(h)
            if f is None:
                return length
            f.write(data)
            return 0
        if op == 0x06:  # SYS_READ {handle, buffer, length} -> bytes not read
            h, buf, length = self.word(arg, 3)
            f = self.files.get(h)
            if f is None:
                return length
            data = f.read(length)
            self.uc.mem_write(buf, data)
            return length - len(data)
        if op == 0x07:  # SYS_READC
            return -1
        if op == 0x08:  # SYS_ISERROR
            return 0
        if op == 0x09:  # SYS_ISTTY {handle}
            (h,) = self.word(arg)
            return 1 if h in (1, 2) else 0
        if op == 0x0A:  # SYS_SEEK {handle, position}
            h, pos = self.word(arg, 2)
            f = self.files.get(h)
            if f is None:
                return -1
            f.seek(pos)
            return 0
        if op == 0x0C:  # SYS_FLEN {handle}
            (h,) = self.word(arg)
            f = self.files.get(h)
            if f is None:
                return -1
            return os.fstat(f.fileno()).st_size
        if op in (0x0D, 0x0E, 0x0F, 0x12):  # TMPNAM, REMOVE, RENAME, SYSTEM: refused
            return -1
        if op == 0x10:  # SYS_CLOCK: centiseconds
            return int((time.time() - self.start) * 100)
        if op == 0x11:  # SYS_TIME
            return int(time.time())
        if op == 0x13:  # SYS_ERRNO
            return self.errno
        if op == 0x15:  # SYS_GET_CMDLINE {buffer, length}
            buf, length = self.word(arg, 2)
            data = self.cmdline.encode()[:length - 1] + b"\0"
            self.uc.mem_write(buf, data)
            self.uc.mem_write(arg + 4, struct.pack("<I", len(data) - 1))
            return 0
        if op == 0x16:  # SYS_HEAPINFO {pointer to 4 words}
            (block,) = self.word(arg)
            heap_base = self.heap_base
            stack_top = RAM + RAM_SIZE
            self.uc.mem_write(block, struct.pack("<4I", heap_base, stack_top - STACK_SIZE, stack_top,
                                                 stack_top - STACK_SIZE))
            return 0
        if op in (0x18, 0x20):  # SYS_EXIT, SYS_EXIT_EXTENDED
            if op == 0x20:
                reason, code = self.word(arg, 2)
            else:
                reason, code = arg, 0
            self.exit_code = code if reason == 0x20026 else 1
            self.uc.emu_stop()
            return 0
        if op == 0x30:  # SYS_ELAPSED {pointer to 2 words}
            t = int((time.time() - self.start) * 1000000)
            self.uc.mem_write(arg, struct.pack("<II", t & 0xFFFFFFFF, t >> 32))
            return 0
        if op == 0x31:  # SYS_TICKFREQ
            return 1000000
        if op == 0x100:  # opendir {path, length}
            name_p, length = self.word(arg, 2)
            path = self.resolve(self.string(name_p, length))
            if not os.path.isdir(path):
                return -1
            h = max(self.dirs, default=0) + 1
            self.dirs[h] = [e for e in os.listdir(path) if os.path.isfile(os.path.join(path, e))]
            return h
        if op == 0x101:  # readdir {handle, buffer, size}
            h, buf, size = self.word(arg, 3)
            entries = self.dirs.get(h)
            if not entries:
                return 0
            name = entries.pop(0).encode("latin-1")[:size]
            self.uc.mem_write(buf, name)
            return len(name)
        if op == 0x102:  # closedir {handle}
            (h,) = self.word(arg)
            self.dirs.pop(h, None)
            return 0
        if op == 0x103:  # chdir {path, length}
            name_p, length = self.word(arg, 2)
            path = self.resolve(self.string(name_p, length))
            if not os.path.isdir(path):
                return -1
            self.cwd = os.path.abspath(path)
            return 0
        if op == 0x104:  # getcwd {buffer, size}
            buf, size = self.word(arg, 2)
            data = self.cwd.encode()
            if len(data) >= size:
                return -1
            self.uc.mem_write(buf, data + b"\0")
            return len(data)
        print("emu: unknown semihosting operation 0x%x" % op, file=sys.stderr)
        return -1


def main():
    if "--" not in sys.argv:
        print(__doc__)
        return 2
    i = sys.argv.index("--")
    opts, argv = sys.argv[1:i], sys.argv[i + 1:]
    elf = opts[0]
    count = None
    callers = []
    if "--callers" in opts:
        callers = opts[opts.index("--callers") + 1].split(",")
    if "--count-frames" in opts:
        a, b = opts[opts.index("--count-frames") + 1].split("-")
        count = (int(a), int(b))
    entry, segs = elf_segments(elf)
    syms = symbols(elf)

    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
    uc.mem_map(FLASH, FLASH_SIZE)
    uc.mem_map(RAM, RAM_SIZE)
    uc.mem_map(CCM, CCM_SIZE)
    uc.mem_map(0xE0000000, 1 << 20)
    for vaddr, data, memsz in segs:
        uc.mem_write(vaddr, data + b"\0" * (memsz - len(data)))

    sh = Semihost(uc, [os.path.basename(elf)] + argv)
    sh.heap_base = (syms.get("end", RAM) + 7) & ~7

    def on_bkpt(uc, address, size, user):
        r0 = uc.reg_read(UC_ARM_REG_R0)
        r1 = uc.reg_read(UC_ARM_REG_R1)
        res = sh.call(r0, r1)
        uc.reg_write(UC_ARM_REG_R0, res & 0xFFFFFFFF)
        uc.reg_write(UC_ARM_REG_PC, (address + 2) | 1)

    for site in bkpt_sites(elf):
        uc.hook_add(UC_HOOK_CODE, on_bkpt, begin=site, end=site)

    def on_unmapped(uc, access, address, size, value, user):
        pc = uc.reg_read(UC_ARM_REG_PC)
        print("emu: unmapped access at 0x%08x (pc 0x%08x, lr 0x%08x)" % (
            address, pc, uc.reg_read(UC_ARM_REG_LR)), file=sys.stderr)
        return False

    uc.hook_add(UC_HOOK_MEM_UNMAPPED, on_unmapped)

    if count:
        import bisect
        import capstone
        md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB | capstone.CS_MODE_MCLASS)
        cache = {}
        funcs = sorted((a & ~1, n) for n, a in syms.items() if FLASH <= a < FLASH + FLASH_SIZE)
        starts = [a for a, n in funcs]
        per_func = {}
        state = {"frame": 0, "insns": 0, "hook": None, "frames": 0}
        frame_sym = syms["next_frame"]
        counter = syms.get("carma_frame_count")

        def on_block(uc, address, size, user):
            n = cache.get(address)
            if n is None:
                code = bytes(uc.mem_read(address, size))
                n = sum(1 for _ in md.disasm_lite(code, address))
                i = bisect.bisect_right(starts, address) - 1
                cache[address] = n = (n, funcs[i][1] if i >= 0 else "?")
            state["insns"] += n[0]
            per_func[n[1]] = per_func.get(n[1], 0) + n[0]

        def on_frame(uc, address, size, user):
            frame = struct.unpack("<I", uc.mem_read(counter, 4))[0] if counter else state["frame"]
            if state["hook"] is not None:
                print("m4frame %d %d instructions" % (frame, state["insns"]), flush=True)
                state["frames"] += 1
            state["insns"] = 0
            on = count[0] <= frame + 1 <= count[1]
            if on and state["hook"] is None:
                state["hook"] = uc.hook_add(UC_HOOK_BLOCK, on_block)
                uc.ctl_flush_tb()  # translated blocks only get the hook when translated again
            elif not on and state["hook"] is not None:
                uc.hook_del(state["hook"])
                uc.ctl_flush_tb()
                state["hook"] = None
                total = sum(per_func.values())
                print("m4frames %d frames, %d instructions a frame" % (
                    state["frames"], total // max(state["frames"], 1)), flush=True)
                for name, n in sorted(per_func.items(), key=lambda kv: -kv[1])[:40]:
                    print("m4func %-40s %5.1f %%" % (name, 100.0 * n / total), flush=True)
                if "report_callers" in state:
                    state["report_callers"]()
            state["frame"] = frame + 1

        uc.hook_add(UC_HOOK_CODE, on_frame, begin=frame_sym, end=frame_sym)

        calls = {}

        def on_call(uc, address, size, user):
            if state["hook"] is None:
                return
            lr = uc.reg_read(UC_ARM_REG_LR) & ~1
            i = bisect.bisect_right(starts, lr) - 1
            key = (user, funcs[i][1] if i >= 0 else "?")
            calls[key] = calls.get(key, 0) + 1

        for name in callers:
            if name not in syms:
                print("emu: no function %s" % name, file=sys.stderr)
                continue
            a = syms[name] & ~1
            uc.hook_add(UC_HOOK_CODE, on_call, name, begin=a, end=a)

        def report_callers():
            for (f, c), n in sorted(calls.items(), key=lambda kv: -kv[1])[:60]:
                print("m4caller %-20s %-40s %8d" % (f, c, n), flush=True)

        state["report_callers"] = report_callers

    uc.reg_write(UC_ARM_REG_SP, RAM + RAM_SIZE)
    t = time.time()
    try:
        uc.emu_start(entry | 1, 0xFFFFFFFE)
    except UcError as e:
        print("emu: stopped: %s (pc 0x%08x, lr 0x%08x)" % (
            e, uc.reg_read(UC_ARM_REG_PC), uc.reg_read(UC_ARM_REG_LR)), file=sys.stderr)
        return 3
    print("emu: exit %s after %.1f s" % (sh.exit_code, time.time() - t), file=sys.stderr)
    return sh.exit_code or 0


if __name__ == "__main__":
    sys.exit(main())
