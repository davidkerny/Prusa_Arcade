#!/usr/bin/env python3
"""Run build/emu/carma.elf (make emu) on an emulated Cortex-M4F (Unicorn).

  python3 tools/emu/run.py build/emu/carma.elf [--count-frames A-B] -- ARGS...

ARGS are the program's command line, as for build/host/carmahost (--dir, --script, --shots, game
options). The ELF is loaded segment by segment at its run addresses into a 16 MB flash at
0x08000000 and a 64 MB RAM at 0x20000000; newlib's ARM semihosting calls (bkpt 0xab: open, read,
write, seek, flen, close, istty, clock, time, errno, command line, heap info, exit) are served
from here, with the game's names opened case-insensitively, relative to a working directory of
the program's own, plus operations of this project's (port/os_host.c, port/emu_posix.c):
0x100-0x102 list a directory (regular files), 0x103 chdir, 0x104 getcwd. The folder of its --dir is
/game to it, wherever that is here: the game keeps the path, and so does the printer's image, which must
not depend on it. Writes go only to
files the program creates itself (the PC test's screenshots; the game's own writes are refused
before they get here, port/os_host.c).

--count-frames A-B counts the M4 instructions of each frame from A to B (a frame ends when the
PC test presents it: next_frame in port/plat_host.c) with a block hook and capstone, on only
for those frames (Python per block: ~1 minute a frame), and prints "m4frame N instructions"
lines, then the average and the functions that took them ("m4func" lines). --callers F,G,...
adds the callers of those functions in the same frames ("m4caller F CALLER calls" lines).

--snapshot-at N FILE saves the machine when frame N begins (the entry of next_frame), and
--snapshot-at-start FILE when the race is loaded and nothing drawn yet (the entry of
carma_race_starting: the snapshot point of HANDOFF.md, phase C): the core
and FPU registers, RAM and CCM (zlib), this runner's semihosting state; the program runs on.
With --arena-shift N both arenas start N bytes later, and --stop-at-snapshot ends the run at the
snapshot: tools/emu/pack_flash.py takes two snapshots of the same race, one of them shifted.
--restore FILE starts from such a snapshot instead of the ELF's entry (the same ELF: its flash
is loaded again), so the race resumes where it was saved: the printer will start a race the
same way from a snapshot built here (HANDOFF.md, phase C). --redirect OLD=NEW rewrites the
start of the paths the program opens for writing (the screenshots of a restored run).
--protect (with --restore) makes the flash data arena read-only and the emulator-only arena
inaccessible, as on the printer: each first write or access per page is reported ("protect"
lines: a block the placement profile put in the wrong place) and let through.
--stack-mark (with --restore) fills the free stack below the restored SP with a pattern and, when
the program ends, reports how deep the race went ("stack" line: the bytes from the top of the RAM
down to the lowest word written, which is what the printer's stack must hold, interrupts aside).

The printer's image (make printer-elf: build/printer/carma.elf, recognised by its
carma_builder_flag) runs here as its snapshot builder (port/xb_plat.h): the flag set to 1, the
printer's own memory map (192 KB SRAM, no more; the flash data right after the image's code), the
loader's code and variables in regions of the emulator only, the snapshot at the entry of
carma_snapshot_point. tools/printer/build_image.py makes the firmware of that snapshot.

Needs the unicorn package (pip install unicorn; capstone for --count-frames).
"""
import atexit
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import zlib

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_BLOCK
from unicorn import UcError, UC_HOOK_MEM_UNMAPPED, UC_HOOK_MEM_WRITE_PROT, UC_HOOK_MEM_READ_PROT
from unicorn import UC_HOOK_MEM_FETCH_PROT, UC_PROT_ALL, UC_PROT_READ, UC_PROT_EXEC, UC_PROT_NONE
from unicorn import UC_MEM_WRITE_PROT
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_PC, UC_ARM_REG_SP
from unicorn.arm_const import UC_ARM_REG_LR, UC_CPU_ARM_CORTEX_M4
from unicorn import arm_const

CORE_REGS = ["R%d" % i for i in range(13)] + ["SP", "LR", "PC", "XPSR", "MSP", "PSP", "CONTROL",
                                              "PRIMASK", "BASEPRI", "FAULTMASK", "FPSCR"]
FPU_REGS = ["D%d" % i for i in range(16)]

FLASH, FLASH_SIZE = 0x08000000, 16 << 20
RAM, RAM_SIZE = 0x20000000, 64 << 20
CCM, CCM_SIZE = 0x10000000, 64 << 10
STACK_SIZE = 256 << 10
# the snapshot builder's arenas (port/mem_track.c, CARMA_EMU): flash data and emulator-only
RO_BASE, RO_END = 0x08400000, 0x08B00000
TEMP_BASE, TEMP_SIZE = 0x30000000, 64 << 20
# the printer's image (tools/printer/printer.ld)
SRAM_SIZE = 192 << 10
EMUDATA, EMUDATA_SIZE = 0x34000000, 64 << 20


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
    GAME = "/game"  # the program's name for the folder of its --dir
    MODES = ["r", "rb", "r+", "r+b", "w", "wb", "w+", "w+b", "a", "ab", "a+", "a+b"]

    def __init__(self, uc, argv, game):
        self.uc = uc
        self.game = game
        self.cmdline = " ".join(argv)
        self.files = {}
        self.next_handle = 3
        self.dirs = {}
        self.cwd = os.getcwd()
        self.errno = 0
        self.exit_code = None
        self.start = time.time()
        self.redirect = None

    def save(self):
        return {"cwd": self.cwd, "game": self.game, "next_handle": self.next_handle, "errno": self.errno,
                "files": {str(h): [f.name, f.mode, f.tell()] for h, f in self.files.items()},
                "dirs": {str(h): e for h, e in self.dirs.items()}}

    def load(self, st):
        self.cwd, self.next_handle, self.errno = st["cwd"], st["next_handle"], st["errno"]
        self.game = st["game"]
        for h, (name, mode, pos) in st["files"].items():
            f = open(name, mode.replace("w", "r+") if "w" in mode else mode)
            f.seek(pos)
            self.files[int(h)] = f
        self.dirs = {int(h): e for h, e in st["dirs"].items()}

    def word(self, addr, n=1):
        return struct.unpack("<%dI" % n, self.uc.mem_read(addr, 4 * n))

    def string(self, addr, length):
        return bytes(self.uc.mem_read(addr, length)).decode("latin-1")

    def path(self, name):
        if self.game and (name + "/").startswith(self.GAME + "/"):
            return self.game + name[len(self.GAME):]
        return name if os.path.isabs(name) else os.path.join(self.cwd, name)

    def resolve(self, name):
        path = self.path(name)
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
            path = self.resolve(name) if m[0] == "r" else self.path(name)
            if m[0] != "r" and self.redirect and path.startswith(self.redirect[0]):
                path = self.redirect[1] + path[len(self.redirect[0]):]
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
            stack_top = RAM + RAM_SIZE  # the printer's image has its own _sbrk() and does not ask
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
            data = (self.GAME if self.cwd == self.game else self.cwd).encode()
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
    snap_at = restore = None
    if "--snapshot-at" in opts:
        i = opts.index("--snapshot-at")
        snap_at = (int(opts[i + 1]), opts[i + 2])
    if "--snapshot-at-start" in opts:
        snap_at = ("start", opts[opts.index("--snapshot-at-start") + 1])
    if "--restore" in opts:
        restore = opts[opts.index("--restore") + 1]
    redirect = None
    if "--redirect" in opts:
        redirect = opts[opts.index("--redirect") + 1].split("=", 1)
    if "--callers" in opts:
        callers = opts[opts.index("--callers") + 1].split(",")
    if "--count-frames" in opts:
        a, b = opts[opts.index("--count-frames") + 1].split("-")
        count = (int(a), int(b))
    entry, segs = elf_segments(elf)
    with open(elf, "rb") as f:
        elf_crc = zlib.crc32(f.read())
    syms = symbols(elf)

    printer = "carma_builder_flag" in syms
    global RAM_SIZE, STACK_SIZE, RO_BASE, RO_END
    stack_top = RAM + RAM_SIZE
    regions = [(RAM, RAM_SIZE), (CCM, CCM_SIZE), (RO_BASE, RO_END - RO_BASE), (TEMP_BASE, TEMP_SIZE),
               (0x08C00000, 0x400000)]
    if printer:
        RAM_SIZE = SRAM_SIZE + syms.get("__spare_ram", 0)  # more only for the split ELF (printer.ld)
        stack_top = syms["__stack_top"]
        STACK_SIZE = stack_top - syms["_eccm"]
        # the flash data: whole pages after the image's code and constants, the statics' first
        RO_BASE = syms["__flashdata_start__"] & ~0xFFF
        RO_END = syms["__fd_arena_limit"]
        # EMUDATA: the builder's own state (files, malloc heap), needed when a builder run is
        # restored; build_image.py leaves it and the arena of temporary blocks out
        regions = [(RAM, RAM_SIZE), (CCM, CCM_SIZE), (RO_BASE, RO_END - RO_BASE),
                   (TEMP_BASE, TEMP_SIZE), (EMUDATA, EMUDATA_SIZE)]

    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
    uc.mem_map(FLASH, FLASH_SIZE)
    uc.mem_map(RAM, RAM_SIZE)
    uc.mem_map(CCM, CCM_SIZE)
    uc.mem_map(TEMP_BASE, TEMP_SIZE)
    if printer:
        uc.mem_map(EMUDATA, EMUDATA_SIZE)
    uc.mem_map(0xE0000000, 1 << 20)
    for vaddr, data, memsz in segs:
        uc.mem_write(vaddr, data + b"\0" * (memsz - len(data)))
    if printer:
        uc.mem_write(syms["carma_builder_flag"], struct.pack("<I", 1))

    game = None
    if "--dir" in argv:
        i = argv.index("--dir") + 1
        game, argv[i] = os.path.abspath(argv[i]), Semihost.GAME
    if argv:
        # semihosting's command line is 255 bytes at most, so through a file (host_main.c). Short ones too: main()'s
        # arguments lie on the stack, and the stack is in the printer's image
        fd, args_file = tempfile.mkstemp(prefix="carma-", suffix=".args")
        atexit.register(os.remove, args_file)
        with os.fdopen(fd, "w") as f:
            f.write("\n".join(argv) + "\n")
        argv = ["--args", args_file]
    sh = Semihost(uc, [os.path.basename(elf)] + argv, game)
    sh.heap_base = (syms.get("end", RAM) + 7) & ~7
    sh.redirect = redirect

    # what tools/emu/pack_flash.py needs to know about a snapshot: where the arenas' first blocks
    # go (the allocator's next free addresses, before --arena-shift moves them) and the size of
    # every block
    arenas = {n: struct.unpack("<I", uc.mem_read(syms[n], 4))[0]
              for n in ("ro_next", "fd_next", "temp_next") if n in syms}
    arena_shift = int(opts[opts.index("--arena-shift") + 1], 0) if "--arena-shift" in opts else 0
    for n, at in arenas.items():
        uc.mem_write(syms[n], struct.pack("<I", at + arena_shift))
    allocs = []
    if snap_at and "carma_alloc" in syms:
        def on_alloc(uc, address, size, user):
            allocs.append(uc.reg_read(UC_ARM_REG_R0))

        uc.hook_add(UC_HOOK_CODE, on_alloc, begin=syms["carma_alloc"] & ~1, end=syms["carma_alloc"] & ~1)

    def reg(name):
        return getattr(arm_const, "UC_ARM_REG_" + name)

    if snap_at:
        counter_sym = syms["carma_frame_count"]

        def on_snap_frame(uc, address, size, user):
            frame = struct.unpack("<I", uc.mem_read(counter_sym, 4))[0]
            if snap_at[0] != "start" and frame + 1 != snap_at[0]:
                return
            core = {n: uc.reg_read(reg(n)) for n in CORE_REGS}
            fpu = {n: uc.reg_read(reg(n)) for n in FPU_REGS}
            top = syms.get("__stack_top", RAM + RAM_SIZE)
            with open(snap_at[1], "wb") as f:
                head = json.dumps({"core": core, "fpu": fpu, "semihost": sh.save(),
                                   "frame": frame + 1, "elf": elf_crc, "allocs": allocs, "arenas": arenas,
                                   "arena_shift": arena_shift, "stack": [top - STACK_SIZE, top]}).encode()
                f.write(struct.pack("<I", len(head)) + head)
                for base_, size_ in regions:
                    blob = zlib.compress(bytes(uc.mem_read(base_, size_)), 1)
                    f.write(struct.pack("<II", base_, len(blob)) + blob)
            print("emu: snapshot of frame %d in %s" % (frame + 1, snap_at[1]), file=sys.stderr)
            if "--stop-at-snapshot" in opts:
                sh.exit_code = 0
                uc.emu_stop()

        start_sym = "carma_snapshot_point" if printer else "carma_race_starting"
        snap_sym = syms[start_sym] if snap_at[0] == "start" else syms["next_frame"]
        uc.hook_add(UC_HOOK_CODE, on_snap_frame, begin=snap_sym & ~1, end=snap_sym & ~1)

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

    uc.reg_write(UC_ARM_REG_SP, stack_top)
    start = entry | 1
    if restore:
        with open(restore, "rb") as f:
            (n,) = struct.unpack("<I", f.read(4))
            head = json.loads(f.read(n))
            if head.get("elf", elf_crc) != elf_crc:
                print("emu: %s comes from another build of the ELF" % restore, file=sys.stderr)
                return 2
            while True:
                hdr = f.read(8)
                if len(hdr) < 8:
                    break
                base_, length = struct.unpack("<II", hdr)
                uc.mem_write(base_, zlib.decompress(f.read(length)))
        for name, v in head["core"].items():
            if name != "PC":
                uc.reg_write(reg(name), v)
        for name, v in head["fpu"].items():
            uc.reg_write(reg(name), v)
        sh.load(head["semihost"])
        start = head["core"]["PC"] | 1
        print("emu: restored frame %d from %s" % (head["frame"], restore), file=sys.stderr)
        if "--protect" in opts:
            uc.mem_protect(RO_BASE, RO_END - RO_BASE, UC_PROT_READ | UC_PROT_EXEC)
            uc.mem_protect(TEMP_BASE, TEMP_SIZE, UC_PROT_NONE)
            lt0, lt1 = syms.get("__loadertext_start__", 0), syms.get("__loadertext_end__", 0)
            if lt1 > lt0:
                # code only loading needs (tools/emu/racecode.py): not in the printer's image
                lo, hi = lt0 & ~0xFFF, (lt1 + 0xFFF) & ~0xFFF
                uc.mem_protect(lo, hi - lo, UC_PROT_NONE)
                print("emu: loader-only code 0x%08x-0x%08x inaccessible" % (lt0, lt1), file=sys.stderr)
            fd0, fd1 = syms.get("__flashdata_start__", 0), syms.get("__flashdata_end__", 0)
            if fd1 > fd0:
                # the static variables placed in flash (tools/emu/flashdata.py), whole pages
                lo, hi = fd0 & ~0xFFF, (fd1 + 0xFFF) & ~0xFFF
                uc.mem_protect(lo, hi - lo, UC_PROT_READ | UC_PROT_EXEC)
                print("emu: flash data variables 0x%08x-0x%08x read-only" % (fd0, fd1), file=sys.stderr)
            seen = set()

            def on_prot(uc, access, address, size, value, user):
                page = address & ~0xFFF
                if page not in seen:
                    seen.add(page)
                    where = ("flash data" if RO_BASE <= address < RO_END else
                             "emulator-only" if TEMP_BASE <= address < TEMP_BASE + TEMP_SIZE else
                             "loader code" if 0x08B00000 <= address < 0x08C00000 else
                             "flash variable")
                    print("protect %s 0x%08x pc 0x%08x lr 0x%08x" % (
                        where, address, uc.reg_read(UC_ARM_REG_PC), uc.reg_read(UC_ARM_REG_LR)),
                        flush=True)
                for pg in range(page, ((address + size - 1) & ~0xFFF) + 0x1000, 0x1000):
                    uc.mem_protect(pg, 0x1000, UC_PROT_ALL)
                if access == UC_MEM_WRITE_PROT:
                    # do the write here: whether the access is tried again is not certain
                    uc.mem_write(address, (value & ((1 << (8 * size)) - 1)).to_bytes(size, "little"))
                return True

            uc.hook_add(UC_HOOK_MEM_WRITE_PROT | UC_HOOK_MEM_READ_PROT | UC_HOOK_MEM_FETCH_PROT, on_prot)
    stack_mark = restore and "--stack-mark" in opts
    if stack_mark:
        sp0 = uc.reg_read(UC_ARM_REG_SP)
        lo = stack_top - STACK_SIZE
        uc.mem_write(lo, b"\xa5\x5a\xc3\x3c" * ((sp0 - 64 - lo) // 4))

    def report_stack():
        if stack_mark:
            lo = stack_top - STACK_SIZE
            data = bytes(uc.mem_read(lo, sp0 - 64 - lo))
            k = 0
            while k + 4 <= len(data) and data[k:k + 4] == b"\xa5\x5a\xc3\x3c":
                k += 4
            print("stack: %d B from the top of the RAM at most (%d B at the snapshot point)%s" % (
                stack_top - (lo + k), stack_top - sp0,
                ", of %d" % STACK_SIZE if printer else ""), flush=True)

    t = time.time()
    try:
        uc.emu_start(start, 0xFFFFFFFE)
    except UcError as e:
        print("emu: stopped: %s (pc 0x%08x, lr 0x%08x)" % (
            e, uc.reg_read(UC_ARM_REG_PC), uc.reg_read(UC_ARM_REG_LR)), file=sys.stderr)
        report_stack()
        return 3
    report_stack()
    print("emu: exit %s after %.1f s" % (sh.exit_code, time.time() - t), file=sys.stderr)
    return sh.exit_code or 0


if __name__ == "__main__":
    sys.exit(main())
