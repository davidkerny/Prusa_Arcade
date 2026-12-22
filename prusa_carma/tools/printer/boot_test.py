#!/usr/bin/env python3
"""Boot the game's firmware image on an emulated xBuddy board and play it.

  python3 tools/printer/boot_test.py IMAGE.bin ELF [options]

IMAGE.bin (tools/printer/build_image.py) is all there is, as on the printer: flash read-only from
0x08020200, SRAM and CCM full of rubbish, and a model of what the firmware's board code
(platform/xbuddy/) talks to: clocks, GPIO, the display on SPI6 with DMA2 (its picture is kept), the
GT911 touch controller on its bit-banged bus, the knob, the nozzle's ADC, the random number
generator. Whatever else is touched stops the run, as a bus fault would on the chip. ELF: for the
names in reports only.

Time: a race frame takes --frame-ms (default 70), a turn of any waiting loop 1 ms; the SysTick
handler runs for each. --play FILE: what the player does, one "MS ACTION..." a line:

  touch X Y | lift | turn N (detents, + = right) | press | release | reset (the button by the display) |
  shot NAME | end

--align N: checks every instruction from race frame N on (slow, ~10 s a frame): the chip faults at
an address that is not a multiple of 4 in the instructions that move several words or FPU registers
(LDRD, LDM, VLDR, ...), which the emulator lets through. Needs capstone.

--monkey SEED: a player at random instead (pedals, recovery, repair, knob, handbrake); where no frame
comes for a while (menu, race over: waits.png) it clicks, and the restart that follows ends the test. A
loop that never ends is a failure, with the callers' names. (The result of a race gets its click from a --play
file as well, without a line for it.)

--restarts N: the first N restarts do not end the test: the board starts again with its RAM as the last race
left it, but for the parts a bootloader may have used, and the choices of the pause menu must still be there.
After "reset" all of the RAM is left, and the choices must be the defaults. A start that leads to no race fails.

--endless: the race's clock never runs out, and every 100 frames the race's heap use is printed. A real
player drives for minutes: what only builds up slowly shows in a few thousand frames, not in 400.

--finish laps|peds|cars: the race is won: from frame 60 on the engine's own functions are called as the game
calls them: a checkpoint every 30 frames until the laps are done, or the opponent's engine is beaten to
death, or there is one pedestrian in the whole town and he dies. Then the bonuses and the result must come.
With --restarts every race is won, and each must end so.
--finish clock: a race must run out of time, once the player (--play tools/printer/time_limit.txt --restarts 2) has
switched the time limit on in the pause menu and started again; without it no race may.

--powerups: every power-up of the game's list in turn, 16 frames each: got as from a barrel, and lost again.

--water: from frame 60 on both cars fall into the demo track's water every 40 frames; it must splash.

--chase: the opponent never counts as seen and pursues the player: it drives without physics, as those far
away do, right up to the player, to the end of its line of sight, where upstream's game ends (oppoproc.c).
From frame 300 on its path leads to a section that does not exist, every 40 frames.

--xl BOM: the board is an XLBuddy (XL) of that revision (its BOM id, e.g. 9, or 5 for an old one with
the buzzer elsewhere; the buzzer's interrupt of those is not run). Its own safe levels, no ADC, and no
pin but the listed ones may become an output (toolheads, bed, USB power, external flash, ESP).

--shots DIR: the display as PNG, for "shot" lines and every --every N race frames. --frames N: stop
after so many (default 300).

Checks for SAFETY.md, reported at the end: every peripheral register block written; heater and fan
outputs never on, stepper drivers never enabled; no write to flash, I2C1-3, SPI5, the backup SRAM or
GT911 configuration. A write to the flash's addresses (a variable the placement profile took for
read-only) is reported with the variable's name, undone at the next frame, as the chip ignores it,
and fails the test. A call of code the image does not hold goes through port/xb_log.c's fault
handler, as on the printer, is reported, and fails the test too: something did not happen that should
have. Exit code 1 when a check fails or the firmware crashes.

Needs the unicorn package.
"""
import bisect
import os
import random
import struct
import sys
import threading
import time
import zlib

from unicorn import Uc, UcError, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE
from unicorn import UC_HOOK_MEM_UNMAPPED, UC_HOOK_MEM_WRITE_PROT, UC_PROT_READ, UC_PROT_EXEC
from unicorn import UC_MEM_WRITE_PROT, UC_PROT_ALL
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M4
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12
from unicorn.arm_const import UC_ARM_REG_PRIMASK

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_image import Elf  # noqa: E402

# port/host_probe.c carma_test_layout: where the game's records keep things, in the ELF's emulator-only part
LAYOUT = ("magic", "current_car", "opponents", "car_spec", "player_to_oppo_d", "flags", "car_master_actor",
          "old_frame_mat", "oldmat", "box_face_ref", "v", "omega", "mat")
WATER = (-70.74, -10.18, 229.46)  # found by carmahost --play water
FINISHED, CHEATING = 0x2, 0x20  # tOpponent_spec's flags
SECTION_NO = 0x30  # its follow_path_data.section_no, from the flags
LIVE, GRUDGE = 8, 4  # sizeof(tOppo_live), its psyche.grudge_against_player
NOWHERE = -1, 0, 9999, 14999, 15024, 19999, 20009, 32767  # as port/host_monkey.c's play_chase()

IMAGE = 0x08020200
FLASH_END = 0x08200000
SRAM, SRAM_SIZE = 0x20000000, 192 << 10
CCM, CCM_SIZE = 0x10000000, 64 << 10
HANG_S = 20  # seconds of this process without a frame: a loop that never ends
ASKED = 500  # so often a frame may ask for the time before every question takes 1 ms: a waiting loop
RETURN = 0x1FFFF000  # the system ROM's page: where an emulated interrupt handler "returns" to
LCD_W, LCD_H = 480, 320

BLOCKS = {  # register blocks by their address / 1 KB
    0x40000000: "TIM2", 0x40003000: "IWDG", 0x40005400: "I2C1", 0x40005800: "I2C2", 0x40005C00: "I2C3",
    0x40007000: "PWR", 0x40012000: "ADC", 0x40015000: "SPI5", 0x40015400: "SPI6", 0x40023800: "RCC",
    0x40023C00: "FLASH", 0x40024000: "BKPSRAM", 0x40026400: "DMA2", 0x50060800: "RNG",
}
for _i, _n in enumerate("ABCDEFGHI"):
    BLOCKS[0x40020000 + _i * 0x400] = "GPIO" + _n
ALLOWED = {"TIM2", "IWDG", "PWR", "ADC", "SPI6", "RCC", "FLASH", "DMA2", "RNG"} | {
    "GPIO" + c for c in "ABCDEFG"}
# (port, pin): the level it must keep once it is an output (platform/xbuddy/safe_state.c)
SAFE = {("B", 1): 0, ("B", 0): 0, ("G", 10): 0, ("B", 9): 1, ("B", 8): 1, ("D", 10): 1, ("G", 2): 0}
# ... on the XLBuddy (--xl BOM): steppers off, chip selects inactive, STEP lines and the CPU fan low
SAFE_XL = {("B", 9): 1, ("B", 8): 1, ("G", 15): 1, ("B", 5): 1, ("G", 10): 1, ("D", 3): 0, ("D", 1): 0, ("D", 14): 0}
SAFE_XL_ALT = {("D", 7): 0, ("D", 5): 0}  # BOM 4 and from 9: X, Y STEP; the buzzer is on PA0
SAFE_XL_OLD = {("A", 0): 0, ("A", 3): 0}  # the others: X, Y STEP; the buzzer is on PD5
# ... and the only other pins that may become outputs there: display and its LEDs, touch, and by the
# board's revision the buzzer (PA0 or PD5), the LED mux (PE9 low: not the side strip) or the strip's data
OUT_XL = {("D", 11), ("D", 15), ("G", 4), ("G", 12), ("G", 13), ("G", 14), ("A", 8), ("C", 9)}


def safe_xl(bom):
    """(levels to keep, pins that may be outputs) of an XLBuddy, platform/xbuddy/otp.h's rules"""
    alt, mux = bom >= 9 or bom == 4, bom >= 9
    safe = {**SAFE_XL, **(SAFE_XL_ALT if alt else SAFE_XL_OLD)}
    safe[("E", 9) if mux else ("E", 6)] = 0
    return safe, OUT_XL | set(safe) | {("A", 0) if alt else ("D", 5)}


def layout(elf):
    at = elf.symbols["carma_test_layout"]
    for start, data in elf.segments:
        if start <= at < start + len(data):
            place = dict(zip(LAYOUT, struct.unpack_from("<%dI" % len(LAYOUT), data, at - start)))
            if place["magic"] == 0x3159414C:  # LAY1
                return place
    raise SystemExit("carma_test_layout: not the one this test knows")


def png(path, w, h, rgb):
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    rows = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


class Display:
    """ILI9488 as platform/xbuddy/lcd.c drives it: 18 bit colour, landscape, B G R a pixel."""

    def __init__(self):
        self.pixels = bytearray(LCD_W * LCD_H * 3)
        self.cmd, self.args = 0, bytearray()
        self.x0 = self.y0 = 0
        self.x1, self.y1 = LCD_W - 1, LCD_H - 1
        self.pos = 0
        self.rest = b""
        self.written = 0

    def command(self, c):
        self.cmd, self.args, self.pos, self.rest = c, bytearray(), 0, b""

    def data(self, d):
        if self.cmd in (0x2A, 0x2B):
            self.args += d
            if len(self.args) == 4:
                a, b = struct.unpack(">HH", self.args)
                if self.cmd == 0x2A:
                    self.x0, self.x1 = a, b
                else:
                    self.y0, self.y1 = a, b
                if b < a or (self.cmd == 0x2A and b >= LCD_W) or (self.cmd == 0x2B and b >= LCD_H):
                    raise ValueError("display window %d-%d" % (a, b))
        elif self.cmd == 0x2C:
            d = self.rest + bytes(d)
            n = len(d) // 3
            self.rest = d[n * 3:]
            self.written += n
            w = self.x1 - self.x0 + 1
            total = w * (self.y1 - self.y0 + 1)
            i = 0
            while i < n:
                x, y = self.pos % w, self.pos // w
                k = min(w - x, n - i)
                o = ((self.y0 + y) * LCD_W + self.x0 + x) * 3
                run = d[i * 3:(i + k) * 3]
                out = bytearray(k * 3)
                out[0::3], out[1::3], out[2::3] = run[2::3], run[1::3], run[0::3]
                self.pixels[o:o + k * 3] = out
                i += k
                self.pos = (self.pos + k) % total


class Touch:
    """GT911 on the bit-banged bus of platform/xbuddy/touch.c: clock PA8, data PC9."""

    def __init__(self):
        self.point = None
        self.fresh = True
        self.scl = self.sda = 1
        self.pull = 0  # the controller holds the data line down
        self.state, self.bits, self.byte = "idle", 0, 0
        self.reg, self.count, self.reading = 0, 0, False
        self.config_writes = 0

    def value(self, reg):
        if 0x8140 <= reg < 0x8144:
            return b"911\0"[reg - 0x8140]
        if reg == 0x814E:
            return (0x80 | (1 if self.point else 0)) if self.fresh else 0
        if 0x814F <= reg < 0x8157 and self.point:
            x, y = self.point
            return bytes([0, y & 255, y >> 8, x & 255, x >> 8, 20, 0, 0])[reg - 0x814F]
        return 0

    def lines(self, scl, sda):
        if self.scl and scl and sda != self.sda:
            if not sda:  # start
                self.state, self.bits, self.byte, self.count = "addr", 0, 0, 0
            else:
                self.state = "idle"
            self.pull = 0
        elif scl and not self.scl and self.state in ("addr", "write"):
            if self.bits < 8:
                self.byte = self.byte << 1 | sda
            self.bits += 1
        elif scl and not self.scl and self.state == "read":
            if self.bits == 8 and sda:
                self.state = "idle"  # not acknowledged: the last byte
            self.bits += 1
        elif not scl and self.scl and self.state != "idle":
            self.falling()
        self.scl, self.sda = scl, sda

    def falling(self):
        if self.state in ("addr", "write"):
            if self.bits == 8:
                self.pull = self.take(self.byte)
            elif self.bits == 9:
                self.pull = 0
                self.bits = self.byte = 0
                if self.state == "addr":
                    self.state = "read" if self.reading else "write"
                    if self.reading:
                        self.out()
        elif self.state == "read":
            if self.bits < 8:
                self.pull = 0 if self.byte >> (7 - self.bits) & 1 else 1
            elif self.bits == 8:
                self.pull = 0
            else:
                self.bits = 0
                self.reg += 1
                self.out()

    def out(self):
        self.byte = self.value(self.reg)
        self.pull = 0 if self.byte & 0x80 else 1

    def take(self, b):
        if self.state == "addr":
            self.reading = bool(b & 1)
            if b >> 1 != 0x5D:
                self.state = "idle"
                return 0
            return 1
        self.count += 1
        if self.count == 1:
            self.reg = b << 8
        elif self.count == 2:
            self.reg |= b
        else:
            if self.reg == 0x814E:
                self.fresh = False
            else:
                self.config_writes += 1
            self.reg += 1
        return 1


class Board:
    def __init__(self, uc, sram):
        self.uc = uc
        self.sram = sram
        self.regs = {}
        self.lcd, self.touch = Display(), Touch()
        self.leds = 0
        self.knob_a = self.knob_b = 1
        self.button = 0
        self.turns = []  # quarter steps still to come
        self.written = {}
        self.problems = []
        self.safe, self.outputs = SAFE, None
        self.allowed = ALLOWED
        self.random = 0x12345678
        self.ms = 0
        self.irq = False  # the display's DMA has finished: its interrupt waits

    # -- pins
    def gpio(self, port):
        return 0x40020000 + "ABCDEFGHI".index(port) * 0x400

    def level(self, port, pin):
        base = self.gpio(port)
        mode = self.regs.get(base, 0) >> (2 * pin) & 3
        odr = self.regs.get(base + 0x14, 0) >> pin & 1
        return (odr if mode == 1 else None)

    def idr(self, port):
        base = self.gpio(port)
        v = 0xFFFF
        mode, odr = self.regs.get(base, 0), self.regs.get(base + 0x14, 0)
        for pin in range(16):
            if mode >> (2 * pin) & 3 == 1 and not odr >> pin & 1:
                v &= ~(1 << pin)
        if port == "C" and self.touch.pull:
            v &= ~(1 << 9)
        if port == "D":
            v = v & ~(3 << 12) | self.knob_a << 13 | self.knob_b << 12
        if port == "G" and self.button:
            v &= ~(1 << 3)
        return v

    def pins_changed(self, port):
        if self.outputs is not None:
            mode = self.regs.get(self.gpio(port), 0)
            for pin in range(16):
                if mode >> (2 * pin) & 3 and (port, pin) not in self.outputs:
                    self.problem("P%s%d is no input any more" % (port, pin))
        for (p, pin), want in self.safe.items():
            if p == port and self.level(p, pin) == 1 - want:
                self.problem("P%s%d driven %d" % (p, pin, 1 - want))
        if port in "AC":
            scl, sda = self.level("A", 8), self.level("C", 9)
            self.touch.lines(1 if scl is None else scl, 1 if sda is None else sda)

    def problem(self, text):
        if text not in self.problems:
            self.problems.append(text)
            print("check: %s (pc 0x%08x)" % (text, self.uc.reg_read(UC_ARM_REG_PC)), flush=True)

    # -- registers
    def read(self, a, size):
        w = a & ~3
        r = self.regs.get(w, 0)
        if w == 0x40023800:  # RCC CR: every oscillator and PLL is ready at once
            r = r & ~0x02020002 | (r & 0x01010001) << 1
        elif w == 0x40023808:
            r = r & ~0xC | (r & 3) << 2
        elif w == 0x40015408:  # SPI6 SR
            r = 0x3
        elif w == 0x40012000:  # ADC1 SR: a sample is there
            r = 0x2
        elif w == 0x4001204C:
            r = 4090  # a cold nozzle
        elif w == 0x50060804:
            r = 1
        elif w == 0x50060808:
            self.random = (self.random * 1103515245 + 12345) & 0xFFFFFFFF
            r = self.random
        elif 0x40020000 <= w < 0x40022400 and w & 0x3FF == 0x10:
            r = self.idr("ABCDEFGHI"[(w - 0x40020000) >> 10])
        return r >> (8 * (a & 3)) & ((1 << (8 * size)) - 1)

    def write(self, a, size, v):
        w = a & ~3
        block = BLOCKS.get(a & ~0x3FF, "0x%08x" % (a & ~0x3FF))
        self.written[block] = self.written.get(block, 0) + 1
        if block not in self.allowed:
            self.problem("a write to %s (0x%08x)" % (block, a))
        if block == "FLASH" and w != 0x40023C00:
            self.problem("a write to the flash controller (0x%08x)" % a)
        if size < 4:
            shift = 8 * (a & 3)
            mask = ((1 << (8 * size)) - 1) << shift
            v = self.regs.get(w, 0) & ~mask | v << shift & mask
        if w == 0x4001540C:  # SPI6 DR
            b = v & 0xFF
            if self.level("D", 11) == 0:
                if self.level("D", 15) == 0:
                    self.lcd.command(b)
                else:
                    self.lcd.data(bytes([b]))
            return
        if 0x40020000 <= w < 0x40022400:
            port = "ABCDEFGHI"[(w - 0x40020000) >> 10]
            base, reg = w & ~0x3FF, w & 0x3FF
            if reg == 0x18:  # BSRR
                self.regs[base + 0x14] = self.regs.get(base + 0x14, 0) & ~(v >> 16) | v & 0xFFFF
            else:
                self.regs[w] = v
            if reg in (0, 0x14, 0x18):
                self.pins_changed(port)
            return
        if w == 0x4002640C:  # DMA2 HIFCR
            self.regs[0x40026404] = self.regs.get(0x40026404, 0) & ~v
            return
        self.regs[w] = v
        if w == 0x40026488 and v & 1:  # stream 5 on: to SPI6, done at once
            n, src = self.regs.get(0x4002648C, 0) & 0xFFFF, self.regs.get(0x40026494, 0)
            if self.regs.get(0x40026490) != 0x4001540C:
                self.problem("DMA to 0x%08x" % self.regs.get(0x40026490, 0))
            if not SRAM <= src <= SRAM + SRAM_SIZE - n:
                self.problem("DMA from 0x%08x: not SRAM" % src)
            data = self.uc.mem_read(src, n)
            if self.level("D", 11) == 0:
                self.lcd.data(data)
            else:
                self.leds += 1
            self.regs[w] = v & ~1
            self.regs[0x40026404] = self.regs.get(0x40026404, 0) | 1 << 11
            self.irq = True


# engine: tRace_over_reason
RACE_OVER = ("all laps done", "every pedestrian dead", "all opponents wasted", "abandoned", "out of time", "demo over")
FINISH = {"laps": "all laps done", "peds": "every pedestrian dead", "cars": "all opponents wasted", "clock": "out of time"}


def main():
    args = sys.argv[1:]

    def opt(name, default=None):
        if name in args:
            i = args.index(name)
            v = args[i + 1]
            del args[i:i + 2]
            return v
        return default

    frame_ms = int(opt("--frame-ms", "70"))
    frames = int(opt("--frames", "300"))
    every = int(opt("--every", "0"))
    shots = opt("--shots")
    play = opt("--play")
    align = opt("--align")
    monkey = opt("--monkey")
    monkey = random.Random(int(monkey)) if monkey else None
    xl = opt("--xl")
    restarts = int(opt("--restarts", "0"))
    endless = "--endless" in args
    if endless:
        args.remove("--endless")
    powerups = "--powerups" in args
    if powerups:
        args.remove("--powerups")
    water, chase = "--water" in args, "--chase" in args
    args = [a for a in args if a not in ("--water", "--chase")]
    finish = opt("--finish")
    if finish is not None and finish not in FINISH:
        raise SystemExit("--finish: laps, peds, cars or clock")
    if len(args) != 2:
        print(__doc__)
        return 2
    image = open(args[0], "rb").read()
    elf = Elf(args[1])
    sym = elf.symbols
    names = sorted((a & ~1, n) for n, a in sym.items() if 0x08000000 <= a < 0x09000000 and not n.startswith("$"))

    def where(a):
        i = bisect.bisect_right(names, (a & ~1, "\x7f")) - 1
        return "%s+0x%x" % (names[i][1], (a & ~1) - names[i][0]) if i >= 0 else "?"

    script = []
    for line in open(play) if play else []:
        p = line.split("#")[0].split()
        if p:
            script.append((int(p[0]), p[1:]))
    script.sort(key=lambda e: e[0])
    if shots:
        os.makedirs(shots, exist_ok=True)

    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
    flash_size = max(FLASH_END, IMAGE + len(image)) - 0x08000000
    if IMAGE + len(image) > FLASH_END:
        print("note: the image is %d B too long for the printer; the emulator gives it more flash" % (
            IMAGE + len(image) - FLASH_END))
    flash_size = (flash_size + 0xFFFF) & ~0xFFFF
    uc.mem_map(0x08000000, flash_size, UC_PROT_READ | UC_PROT_EXEC)
    uc.mem_write(0x08000000, b"\xff" * flash_size)
    uc.mem_write(IMAGE, image)
    rubbish = b"\xa5\x5a\xc3\x3c"
    uc.mem_map(SRAM, SRAM_SIZE)
    uc.mem_write(SRAM, bytes(0x100) + rubbish * ((SRAM_SIZE - 0x100) // 4))
    uc.mem_map(CCM, CCM_SIZE)
    uc.mem_write(CCM, rubbish * (CCM_SIZE // 4))
    uc.mem_map(0x1FFF7000, 0x1000, UC_PROT_READ)
    uc.mem_write(0x1FFF7800, bytes([4, 0, 0, int(xl or 37)]) + b"\xff" * 0x20C)  # OTP: the board's BOM
    uc.mem_map(RETURN, 0x1000, UC_PROT_READ | UC_PROT_EXEC)
    uc.mem_map(0xE0000000, 0x100000)  # the core's own registers: plain memory
    board = Board(uc, uc)
    if xl:
        board.safe, board.outputs = safe_xl(int(xl))
        board.allowed = ALLOWED - {"ADC"}
    for base, size in ((0x40000000, 0x80000), (0x50000000, 0x61000)):
        uc.mmio_map(base, size, lambda uc, off, sz, b: board.read(b + off, sz), base,
                    lambda uc, off, sz, v, b: board.write(b + off, sz, v), base)

    state = {"why": None, "frames": 0, "skip": None, "ticks": 0, "end": False}

    lost = []  # writes to flash to undo
    data_names = sorted((a, n) for n, a in sym.items() if 0x08000000 <= a < 0x08A00000 and not n.startswith("$"))

    def on_bad(uc, access, address, size, value, user):
        if access == UC_MEM_WRITE_PROT and address >= IMAGE:
            i = bisect.bisect_right(data_names, (address, "\x7f")) - 1
            name = "%s+0x%x" % (data_names[i][1], address - data_names[i][0])
            if address >= sym["__fd_arena_start"]:
                name = "a block at 0x%08x" % address
            board.problem("a write to flash: %s from %s" % (name, where(uc.reg_read(UC_ARM_REG_PC))))
            page = address & ~0xFFF
            lost.append((page, bytes(uc.mem_read(page, 0x2000))))
            uc.mem_protect(page, 0x2000, UC_PROT_ALL)
            return True
        pc, lr, sp = (uc.reg_read(r) for r in (UC_ARM_REG_PC, UC_ARM_REG_LR, UC_ARM_REG_SP))
        state["why"] = "%s 0x%08x at pc 0x%08x (%s), lr 0x%08x (%s), sp 0x%08x" % (
            {16: "read of", 17: "write to", 20: "write to", 19: "read of", 21: "jump to"}.get(access, "access %d to" % access),
            address, pc, where(pc), lr, where(lr), sp)
        return False

    uc.hook_add(UC_HOOK_MEM_UNMAPPED | UC_HOOK_MEM_WRITE_PROT, on_bad)

    checked = {}

    def on_instruction(uc, address, size, user):
        insn = checked.get(address)
        if insn is None:
            insn = checked[address] = decode(address)
        if insn and (uc.reg_read(insn[0]) + insn[1]) & 3:
            board.problem("%s at 0x%08x (%s): unaligned address 0x%08x" % (
                insn[2], address, where(address), uc.reg_read(insn[0]) + insn[1]))

    def decode(address):
        """(base register, offset, text) of an instruction that needs an aligned address, or False"""
        insn = next(disassembler.disasm(bytes(uc.mem_read(address, 4)), address), None)
        if insn is None or not insn.mnemonic.startswith(("ldrd", "strd", "ldm", "stm", "vldr", "vstr", "vldm", "vstm")):
            return False
        for op in insn.operands:
            if op.type == capstone.arm.ARM_OP_MEM:
                base, offset = op.mem.base, op.mem.disp
                break
        else:
            base, offset = insn.operands[0].reg, 0
        if insn.reg_name(base) in ("sp", "pc"):
            return False
        return registers[insn.reg_name(base)], offset, insn.mnemonic + " " + insn.op_str

    def check_alignment():
        uc.ctl_flush_tb()  # code translated so far has no hook in it
        uc.hook_add(UC_HOOK_CODE, on_instruction, begin=IMAGE, end=IMAGE + len(image))

    if align is not None:
        import capstone
        import capstone.arm
        disassembler = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB | capstone.CS_MODE_MCLASS)
        disassembler.detail = True
        registers = {"r%d" % i: UC_ARM_REG_R0 + i for i in range(13)}
        registers.update(sb=UC_ARM_REG_R0 + 9, sl=UC_ARM_REG_R0 + 10, fp=UC_ARM_REG_R0 + 11, ip=UC_ARM_REG_R12, lr=UC_ARM_REG_LR)
    swap, delay, kick = (sym[n] & ~1 for n in ("P_Swap", "board_delay_ms", "board_kick_watchdog"))
    fatal = {sym[n] & ~1: n for n in ("xb_error_screen", "board_reboot", "board_reboot_to_bootloader") if n in sym}

    def on_stop(uc, address, size, user):
        if state["in_tick"]:
            return
        if address == clock:
            state["asked"] += 1
        if address in during and not board.irq and not (address == clock and state["asked"] > ASKED):
            return
        if state["skip"] == address:
            state["skip"] = None
            return
        state["at"] = address
        uc.emu_stop()

    clock = sym["P_GetTicks"] & ~1
    state["in_tick"], state["asked"] = False, 0
    state["frame_ms"], state["frame_t"] = 0, time.process_time()

    def callers():
        """What look like return addresses on the stack"""
        sp = uc.reg_read(UC_ARM_REG_SP)
        words = struct.unpack("<128I", uc.mem_read(sp, 512)) if CCM <= sp <= CCM + CCM_SIZE - 512 else ()
        found = [where(w & ~1) for w in words if w & 1 and 0x08020200 <= w < sym["__flashdata_start__"]]
        return ", ".join([where(uc.reg_read(UC_ARM_REG_LR) & ~1)] + found[:12])

    # what runs while the display gets the picture: the interrupt comes there too
    during = [sym[n] & ~1 for n in ("xgio_input", "P_GetTicks", "BrMatrix34Mul", "BrVector3Normalise") if n in sym]
    for a in [swap, delay, kick] + during + list(fatal):  # every waiting loop kicks the watchdog
        uc.hook_add(UC_HOOK_CODE, on_stop, begin=a, end=a)

    tick = sym["SysTick_Handler"] | 1
    quarters = [(1, 1), (0, 1), (0, 0), (1, 0)]
    board.phase = 0

    def save(name):
        if shots:
            png(os.path.join(shots, name + ".png"), LCD_W, LCD_H, bytes(board.lcd.pixels))

    def do(action):
        if action[0] == "touch":
            board.touch.point = (int(action[1]), int(action[2]))
        elif action[0] == "lift":
            board.touch.point = None
        elif action[0] == "turn":
            n = int(action[1])
            board.turns += [1 if n > 0 else -1] * (2 * abs(n))
        elif action[0] == "press":
            board.button = 1
        elif action[0] == "release":
            board.button = 0
        elif action[0] == "reset":
            state["reset"] = True
        elif action[0] == "shot":
            save(action[1])
        elif action[0] == "end":
            state["end"] = True
        else:
            raise SystemExit("unknown action: " + " ".join(action))

    def random_player(r):
        if r.random() < 0.04:
            board.touch.point = r.choice([(100, 60)] * 7 + [(100, 260)] * 2 + [None])
        elif r.random() < 0.004:
            board.touch.point = (380, r.choice([60, 260]))
        if r.random() < 0.15:
            board.turns += [r.choice([1, -1])] * (2 * r.randrange(1, 5))
        board.button = 1 if r.random() < (0.8 if board.button else 0.02) else 0

    # The end of a DMA transfer interrupts the firmware where it stops for this test: a piece of
    # the picture lasts a tenth of a millisecond on the printer.
    irq = struct.unpack_from("<I", image, (16 + 68) * 4)[0]

    def returned(what):
        at = uc.reg_read(UC_ARM_REG_PC)
        if at & ~1 != RETURN:
            raise SystemExit("boot test: failed: %s does not return: at 0x%08x (%s) after %d frames, called from %s" % (
                what, at, where(at), state["frames"], callers()))

    def run_irqs(n):
        ctx = uc.context_save()
        state["in_tick"] = True
        while n and board.irq:
            n -= 1
            board.irq = False
            uc.reg_write(UC_ARM_REG_LR, RETURN | 1)
            uc.emu_start(irq, RETURN)
            returned("the display's interrupt")
            uc.context_restore(ctx)
            state["irqs"] = state.get("irqs", 0) + 1
        state["in_tick"] = False

    def run_ticks(n):
        ctx = uc.context_save()
        state["in_tick"] = True
        for _ in range(n):
            board.ms += 1
            board.touch.fresh |= board.ms % 10 == 0
            while script and script[0][0] <= board.ms:
                do(script.pop(0)[1])
            if board.turns and board.ms % 8 == 0:
                board.phase = (board.phase - board.turns.pop(0)) % 4
                board.knob_a, board.knob_b = quarters[board.phase]
            uc.reg_write(UC_ARM_REG_LR, RETURN | 1)
            uc.emu_start(tick, RETURN)
            returned("the clock's interrupt")
            uc.context_restore(ctx)
        state["in_tick"] = False
        run_irqs(8 * n)

    def call(name, *values):
        """Runs a function of the firmware in between, as if the game had called it here; its result"""
        ctx = uc.context_save()
        state["in_tick"] = True
        for r, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), values):
            uc.reg_write(r, v)
        uc.reg_write(UC_ARM_REG_LR, RETURN | 1)
        try:
            uc.emu_start(sym[name] | 1, RETURN)
        except UcError as e:
            raise SystemExit("boot test: failed: %s: %s" % (name, state["why"] or "%s at 0x%08x (%s), from %s" % (
                e, uc.reg_read(UC_ARM_REG_PC), where(uc.reg_read(UC_ARM_REG_PC)), callers())))
        returned(name)
        result = uc.reg_read(UC_ARM_REG_R0)
        uc.context_restore(ctx)
        state["in_tick"] = False
        return result

    def word(a):
        return struct.unpack("<I", uc.mem_read(a, 4))[0]

    def reason():
        """tRace_over_reason, -1 while the race goes on"""
        return struct.unpack("<b", uc.mem_read(sym["gRace_over_reason"], 1))[0]

    def win(frame):
        """--finish: brings the race to its end the way a good player does"""
        if frame < 60 or reason() >= 0:
            return
        if finish == "laps" and frame % 30 == 0:
            call("IncrementCheckpoint")
        elif finish == "cars" and frame == 60:
            call("DamageUnit2", call("GetCarSpec", 2, 0), 0, 99)  # eVehicle_opponent, eDamage_engine
        elif finish == "peds" and frame == 60:
            uc.mem_write(sym["gTotal_peds"], struct.pack("<I", 1))
            first = word(sym["gPedestrian_array"])
            size = next(n for n in range(4, 512, 4) if word(first + n) == word(first))  # its magic number
            for i in range(word(sym["gPed_count"])):  # power-ups are in the list as well
                if reason() < 0:
                    call("KillPedestrian", first + i * size)
                    call("CheckLastPed")
        if reason() >= 0:
            print("frame %d of the race: %s" % (frame, RACE_OVER[reason()]), flush=True)

    def next_powerup(frame):
        """--powerups"""
        turn, step = divmod(frame - 20, 16)
        if turn < 0:
            return
        if turn == word(sym["gNumber_of_powerups"]) and step == 0:
            print("power-ups: all %d got and lost" % turn, flush=True)
            state["powerups"] = True
        elif turn < word(sym["gNumber_of_powerups"]):
            if step == 0:
                state["got"] = call("GotPowerup", call("GetCarSpec", 0, 0), turn)  # eVehicle_self
            elif step == 12 and state["got"] < 1000:  # not -1: tPowerup_live: got_time, lose_time, current_value
                live = word(sym["gPowerup_live"]) + 16 * state["got"]
                if word(live):
                    uc.mem_write(live + 4, struct.pack("<II", 0, 0))  # the time is up, none left
            elif step == 15 and state["got"] < 1000 and word(word(sym["gPowerup_live"]) + 16 * state["got"]):
                board.problem("power-up %d is not lost" % state["got"])

    place = layout(elf) if water or chase else None
    dice = random.Random(1)

    def put_car(car, at, v):
        """A car to a place, at a speed (port/host_monkey.c put_this_car())"""
        mat = word(car + place["car_master_actor"]) + place["mat"]
        uc.mem_write(mat + 36, struct.pack("<3f", *at))
        m = bytes(uc.mem_read(mat, 48))
        uc.mem_write(car + place["old_frame_mat"], m)
        uc.mem_write(car + place["oldmat"], m[:36] + struct.pack("<3f", *(6.9 * x for x in at)))
        uc.mem_write(car + place["box_face_ref"], struct.pack("<I", word(sym["gFace_num__car"]) - 2 & 0xFFFFFFFF))
        uc.mem_write(car + place["v"], struct.pack("<3f", *v))
        uc.mem_write(car + place["omega"], bytes(12))

    def into_the_water(frame):
        """--water"""
        if frame >= 60 and frame % 40 == 20:
            for i in 0, 1:
                put_car(call("GetCarSpec", 2 * i, 0), (WATER[0] + 0.5 * i, WATER[1] + 0.1, WATER[2]),
                        (dice.uniform(-9, 9), -8, dice.uniform(-9, 9)))
        state["wet"] = state.get("wet", 0) + (word(sym["gSplash_flags"]) != 0)

    def out_of_sight(frame):
        """--chase"""
        oppo = sym["gProgram_state"] + place["opponents"]
        flags = word(oppo + place["flags"])
        uc.mem_write(sym["gIn_view_distance"], bytes(4))
        uc.mem_write(oppo + place["flags"], struct.pack("<I", flags & ~FINISHED))
        uc.mem_write(word(sym["gOppo_live"]) + LIVE * word(oppo) + GRUDGE, bytes([100]))  # below 15 it gives up
        if frame % 100 == 60:
            call("NewObjective", oppo, 2, sym["gProgram_state"] + place["current_car"])  # eOOT_pursue_and_twat
        near = struct.unpack("<f", uc.mem_read(oppo + place["player_to_oppo_d"], 4))[0] < 5
        state["near"] = state.get("near", 0) + (near and flags & CHEATING != 0)
        section = oppo + place["flags"] + SECTION_NO
        n = struct.unpack("<h", uc.mem_read(section, 2))[0]
        state["line"] = state.get("line", 0) + (n == 10000 and flags & CHEATING != 0)
        state["sections"] = state.get("sections", 0) + (n == 10000 or n >= 15000)
        if frame > 300 and frame % 40 == 0 and state["sections"] > 20:
            uc.mem_write(section, struct.pack("<h", NOWHERE[state.get("lost", 0) % len(NOWHERE)]))
            state["lost"] = state.get("lost", 0) + 1

    loader = sym["__loader_start"], sym["__loader_end"]
    missed = {}

    def missing(at):
        """A jump to code outside the image: the bus fault and port/xb_log.c's way out of it"""
        missed[where(at)] = missed.get(where(at), 0) + 1
        if missed[where(at)] == 1:
            print("no code: %s 0x%08x, from 0x%08x (%s), frame %d" % (where(at), at, uc.reg_read(
                UC_ARM_REG_LR), where(uc.reg_read(UC_ARM_REG_LR)), state["frames"]), flush=True)
        ctx = uc.context_save()
        sp = (uc.reg_read(UC_ARM_REG_SP) - 104) & ~7
        frame = [uc.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
                                          UC_ARM_REG_R12, UC_ARM_REG_LR)] + [at, 0x01000000]
        uc.mem_write(sp, struct.pack("<8I", *frame))
        uc.mem_write(0xE000ED28, struct.pack("<I", 1 << 8))  # CFSR: IBUSERR
        uc.reg_write(UC_ARM_REG_SP, sp)
        uc.reg_write(UC_ARM_REG_R0, sp)
        uc.reg_write(UC_ARM_REG_R1, 5)
        uc.reg_write(UC_ARM_REG_LR, RETURN | 1)
        state["in_tick"] = True
        uc.emu_start(sym["xb_fault_c"] | 1, RETURN)
        state["in_tick"] = False
        frame = struct.unpack("<8I", uc.mem_read(sp, 32))
        uc.context_restore(ctx)
        uc.reg_write(UC_ARM_REG_R0, frame[0])
        return frame[6] | 1

    DEFAULTS = (True, False)  # the printer starts without a time limit and with whole pictures

    def choices():
        """What the pause menu chooses (from 0.0.14 on): no time limit, the picture in stripes"""
        return (word(sym["carma_no_time_limit"]) != 0, uc.mem_read(sym["interlace"], 1)[0] != 0)

    def judge():
        """A race is over, or the run: how it ended"""
        over = reason()
        ends.append(over)
        if over == RACE_OVER.index("out of time") and remembers and choices()[0]:
            board.problem("out of time without a time limit")
        if finish not in (None, "clock") and over != RACE_OVER.index(FINISH[finish]):
            board.problem("--finish %s: race %d did not end so" % (finish, len(ends)))

    def restart(button):
        """The chip resets: its registers forget, its RAM does not, but the bootloader uses some of it"""
        print("%s after %d frames, %d ms" % ("the reset button" if button else "restart", state["frames"], board.ms), flush=True)
        if button:
            state["chosen"] = DEFAULTS
        else:
            judge()
            state["chosen"] = choices()
            for a, n in (SRAM + 0x100, 0x10000), (SRAM + SRAM_SIZE - 0x2000, 0x2000), (CCM, 0x4000):
                uc.mem_write(a, rubbish * (n // 4))
        state["waits"], state["skip"], state["from"] = False, None, state["frames"]
        board.regs, board.irq = {}, False
        uc.mem_write(0xE0000000, bytes(0x100000))
        uc.reg_write(UC_ARM_REG_PRIMASK, 0)
        uc.reg_write(UC_ARM_REG_SP, struct.unpack_from("<I", image, 0)[0])
        state["frame_ms"], state["frame_t"], state["asked"] = board.ms, time.process_time(), 0
        return struct.unpack_from("<I", image, 4)[0] | 1

    ends = []  # how the races ended
    remembers = "interlace" in sym and "carma_no_time_limit" in sym  # from 0.0.14 on
    state["chosen"], state["from"] = DEFAULTS if remembers else None, 0  # what the next race must start with; its first frame
    sp, pc = struct.unpack_from("<II", image, 0)
    uc.reg_write(UC_ARM_REG_SP, sp)
    t0 = time.time()
    crashed = None
    pc |= 1

    def watch():
        """Stops a frame that takes too long. (Unicorn's own time limit starts a thread at every emu_start(), and a frame
        has hundreds of them: two thirds of a run went into waiting for those.)"""
        while True:
            time.sleep(1)
            if time.process_time() - state["frame_t"] > HANG_S:
                uc.emu_stop()

    threading.Thread(target=watch, daemon=True).start()
    while not crashed and not state["end"] and state["frames"] < frames:
        if state.pop("reset", False):
            pc = restart(True)
        state["at"] = None
        try:
            uc.emu_start(pc, 0xFFFFFFFE)
        except UcError as e:
            at = uc.reg_read(UC_ARM_REG_PC)
            if loader[0] <= at < loader[1]:
                pc = missing(at)
                if pc:
                    continue
            crashed = state["why"] or "%s at pc 0x%08x (%s), lr 0x%08x (%s)" % (
                e, uc.reg_read(UC_ARM_REG_PC), where(uc.reg_read(UC_ARM_REG_PC)),
                uc.reg_read(UC_ARM_REG_LR), where(uc.reg_read(UC_ARM_REG_LR)))
            break
        a = state["at"]
        if a is None or board.ms - state["frame_ms"] > 10000 + frame_ms or time.process_time() - state["frame_t"] > HANG_S:
            crashed = "hangs at 0x%08x (%s), called from %s" % (
                uc.reg_read(UC_ARM_REG_PC), where(uc.reg_read(UC_ARM_REG_PC)), callers())
            break
        if a in fatal:
            if fatal[a] == "xb_error_screen":
                def text(p):
                    return bytes(uc.mem_read(p, 200)).split(b"\0")[0].decode("latin-1") if p else ""
                crashed = "error screen: %s: %s" % (text(uc.reg_read(UC_ARM_REG_R0)), text(uc.reg_read(UC_ARM_REG_R1)))
                # let it draw the screen for the picture
                state["in_tick"] = True
                try:
                    uc.emu_start(a | 1, 0xFFFFFFFE, count=40000000)
                except UcError:
                    pass
                save("error")
            elif fatal[a] == "board_reboot" and len(ends) < restarts:
                pc = restart(False)
                continue
            elif fatal[a] == "board_reboot" and state.get("waits"):
                print("a click on the last screen (waits.png) restarts the printer, after %d frames" % state["frames"])
            else:
                crashed = fatal[a]
            break
        if a in during:
            run_irqs(1)
            if state["asked"] > ASKED:  # a loop that only watches the clock (FadePaletteDown())
                run_ticks(1)
            state["skip"] = a
            pc = a | 1
            continue
        if a == delay:
            run_ticks(uc.reg_read(UC_ARM_REG_R0))
            pc = uc.reg_read(UC_ARM_REG_LR) | 1
            continue
        if a == swap:
            while lost:
                page, old = lost.pop()
                uc.mem_write(page, old)
                uc.mem_protect(page, len(old), UC_PROT_READ | UC_PROT_EXEC)
            if monkey:
                random_player(monkey)
            state["frames"] += 1
            if state["chosen"] is not None:
                print("a race starts: (no time limit, stripes) = %s" % (choices(),), flush=True)
                if choices() != state["chosen"]:
                    board.problem("that should be %s" % (state["chosen"],))
                state["chosen"] = None
            if finish and finish != "clock":
                win(state["frames"] - state["from"])
            if powerups:
                next_powerup(state["frames"])
            if water:
                into_the_water(state["frames"])
            if chase:
                out_of_sight(state["frames"])
            if endless:
                if struct.unpack("<i", uc.mem_read(sym["gTimer"], 4))[0] < 60000:
                    uc.mem_write(sym["gTimer"], struct.pack("<i", 60000))
                if state["frames"] % 100 == 0:
                    use, peak, bad = (struct.unpack("<I", uc.mem_read(sym[n], 4))[0]
                                      for n in ("race_use", "race_peak", "carma_alloc_failures"))
                    print("frame %d, %d s: race heap %d B, at most %d, refused %d" % (
                        state["frames"], board.ms // 1000, use, peak, bad), flush=True)
            state["frame_ms"], state["frame_t"], state["asked"] = board.ms, time.process_time(), 0
            if align is not None and state["frames"] == int(align):
                check_alignment()
            if every and state["frames"] % every == 1:
                save("f%05d" % (state["frames"] - 1))
        still = board.ms - state["frame_ms"] - frame_ms
        if still > 2500 and (monkey or reason() >= 0):  # a menu, or the race is over: the player clicks
            if not state.get("waits"):
                save("waits")
            state["waits"] = True
            board.button = 1 if still % 1000 < 150 else 0
        elif a == swap:
            state["waits"] = False
        state["skip"] = a
        pc = a | 1
        run_ticks(frame_ms if a == swap else 1)

    if not state.get("waits"):
        save("last")
    log = bytes(uc.mem_read(sym["log_buf"], 1024)).split(b"\0")[0].decode("latin-1") if "log_buf" in sym else ""
    ccm = bytes(uc.mem_read(sym["_eccm"], sym["__stack_top"] - sym["_eccm"]))
    k = 0
    while k + 4 <= len(ccm) and ccm[k:k + 4] == b"\xa5\x5a\xc3\x3c":
        k += 4
    print("log:\n  " + log.replace("\n", "\n  "))
    print("%d race frames, %d ms on the printer's clock, %.0f s here; the LEDs written %d times" % (
        state["frames"], board.ms, time.time() - t0, board.leds))
    print("the display's interrupts: %d" % state.get("irqs", 0))
    print("stack: at most %d B of %d" % (len(ccm) - k, len(ccm)))
    if xl:
        out = ["P%s%d" % (p, i) for p in "ABCDEFGHI" for i in range(16)
               if board.regs.get(board.gpio(p), 0) >> (2 * i) & 3]
        off = [k for k, want in board.safe.items() if board.level(*k) != want]
        print("XLBuddy BOM %s: outputs %s" % (xl, " ".join(out)))
        if off:
            board.problems.append("not driven to its safe level: " + " ".join("P%s%d" % k for k in off))
    print("registers written: " + ", ".join("%s %d" % e for e in sorted(board.written.items())))
    # how the races ended; the demo's own limit of 4 minutes must stay off (harness.c demo_timeout)
    judge()
    if finish == "clock" and RACE_OVER.index("out of time") not in ends:
        board.problems.append("--finish clock: no race ran out of time")
    if remembers:
        print("raced %.1f s, time limit: %s" % (word(sym["carma_race_ms"]) / 1000, "none" if choices()[0] else "original"))
    if state["chosen"] is not None:
        board.problems.append("no race started after the last start")
    if len(ends) <= restarts:
        board.problems.append("--restarts %d: only %d" % (restarts, len(ends) - 1))
    for over in ends:
        if 0 <= over < len(RACE_OVER):
            print("the race ended: " + RACE_OVER[over])
            if RACE_OVER[over] == "demo over":
                board.problems.append("the race ended by the demo's time limit")
    if powerups and not state.get("powerups"):
        board.problems.append("--powerups: not all of them came (more --frames)")
    for on, what, n in (water, "splashes in the water", state.get("wet", 0)), (
            chase, "an opponent without physics near the player", state.get("near", 0)), (
            chase, "it slides along the line of sight", state.get("line", 0)), (
            chase, "its path leads nowhere", state.get("lost", 0)):
        if on:
            print("%s: %d frames" % (what, n))
            if not n:
                board.problems.append("no " + what)
    if missed:
        board.problems.append("functions the image does not hold: " + ", ".join(
            "%s (%d times)" % e for e in sorted(missed.items())))
    complaints = word(sym["xb_missing"]) - sum(missed.values())  # xb_dispatch.c carma_complaint()
    if complaints:
        board.problems.append("the engine called its debugger %d times, last at %s" % (
            complaints, where(word(sym["xb_missing_pc"]))))
    if align is not None:
        print("alignment checked at %d instructions" % sum(1 for e in checked.values() if e))
    if board.touch.config_writes:
        board.problems.append("GT911 configuration written")
    if crashed:
        print("CRASH after %d frames: %s" % (state["frames"], crashed))
        print("pc 0x%08x (%s), lr 0x%08x (%s)" % (uc.reg_read(UC_ARM_REG_PC), where(uc.reg_read(UC_ARM_REG_PC)),
                                                  uc.reg_read(UC_ARM_REG_LR), where(uc.reg_read(UC_ARM_REG_LR))))
    print("boot test: %s" % ("failed: " + "; ".join(board.problems + ([crashed] if crashed else []))
                             if board.problems or crashed else "ok"))
    return 1 if board.problems or crashed else 0


if __name__ == "__main__":
    sys.exit(main())
