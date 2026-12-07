#!/usr/bin/env python3
"""Host tests: the emulator, tape loading, snapshots and the firmware UI loop on a PC.

  python3 tests/run_tests.py build/zxhost [ROMDIR]

ROMDIR (or $ZX_ROMS, default release/usb-starter/ZX/ROM) holds 48.rom, 128-0.rom and
128-1.rom, the same files as ZX/ROM on the USB drive.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mktape  # noqa: E402
import mkz80  # noqa: E402

YELLOW = (0xD4, 0xD4, 0x00)
BLUE = (0x00, 0x00, 0xD4)


def read_ppm(path):
    data = open(path, "rb").read()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    px = parts[3]
    return w, h, px


def pixel(img, x, y):
    w, _, px = img
    i = (y * w + x) * 3
    return tuple(px[i:i + 3])


def count(img, colour, y0, y1):
    w, _, _ = img
    return sum(1 for y in range(y0, y1) for x in range(w) if pixel(img, x, y) == colour)


class Runner:
    def __init__(self, exe, drive):
        self.exe, self.drive = exe, drive
        self.failed = 0
        self.passed = 0

    def run(self, *args, timeout=120):
        r = subprocess.run([self.exe, self.drive, *args], capture_output=True, text=True, timeout=timeout)
        if r.returncode != 0 or "unknown" in r.stderr:
            raise AssertionError(f"exit {r.returncode}: {r.stderr.strip()}")
        return r.stdout

    def check(self, name, fn):
        try:
            fn()
            print(f"  ok    {name}")
            self.passed += 1
        except Exception as e:  # noqa: BLE001
            print(f"  FAIL  {name}: {e}")
            self.failed += 1


def main():
    exe = os.path.abspath(sys.argv[1])
    roms = sys.argv[2] if len(sys.argv) > 2 else os.environ.get("ZX_ROMS", os.path.join(HERE, "..", "release", "usb-starter", "ZX", "ROM"))
    need = ["48.rom", "128-0.rom", "128-1.rom"]
    if not all(os.path.exists(os.path.join(roms, n)) for n in need):
        print(f"skipped: ROMs not found in {roms} (want {', '.join(need)})")
        return 0

    tmp = tempfile.mkdtemp(prefix="zxtest")
    try:
        drive = os.path.join(tmp, "drive")
        os.makedirs(os.path.join(drive, "ZX", "ROM"))
        os.makedirs(os.path.join(drive, "ZX", "test"))
        for n in need:
            shutil.copy(os.path.join(roms, n), os.path.join(drive, "ZX", "ROM", n))
        bs = mktape.blocks()
        open(os.path.join(drive, "ZX", "test", "mk4test.tap"), "wb").write(mktape.tap(bs))
        open(os.path.join(drive, "ZX", "test", "mk4test.tzx"), "wb").write(mktape.tzx(bs))
        open(os.path.join(drive, "ZX", "test", "mk4turbo.tzx"), "wb").write(mktape.tzx(bs, turbo=True))
        t = Runner(exe, drive)
        shot = lambda n: os.path.join(tmp, n)  # noqa: E731

        def test_program_ran(img):
            assert count(img, YELLOW, 200, 250) > 10000, "no yellow paper: the program did not run"
            assert count(img, BLUE, 240, 280) > 200, "no blue text"

        def boot48():
            t.run("frames", "120", "shot", shot("b48.ppm"))
            img = read_ppm(shot("b48.ppm"))
            dark = sum(1 for y in range(286, 306) for x in range(48, 432) if sum(pixel(img, x, y)) < 300)
            assert dark > 300, "no copyright line at the bottom"

        def boot128():
            t.run("model128", "frames", "150", "shot", shot("b128.ppm"))
            img = read_ppm(shot("b128.ppm"))
            assert len({pixel(img, x, 100) for x in range(48, 432)}) > 2, "128K menu not drawn"

        def tape(name, *extra, frames="600"):
            def f():
                t.run(*extra, "load", f"/ZX/test/{name}", "frames", frames, "shot", shot(name + ".ppm"), timeout=300)
                test_program_ran(read_ppm(shot(name + ".ppm")))
            return f

        def snapshot():
            out = t.run("load", "/ZX/test/mk4test.tap", "frames", "600", "save", "key", "a", "qload")
            assert "save: 1" in out and "qload: 1" in out, out
            t.run("model48", "frames", "100", "load", "/ZX/SAVES/mk4test.sna", "frames", "5", "shot", shot("snap.ppm"))
            test_program_ran(read_ppm(shot("snap.ppm")))
            assert os.path.exists(os.path.join(drive, "ZX", "SAVES", "mk4test.sna")), "no .sna written"

        def z80(name):
            def f():
                sna = os.path.join(drive, "ZX", "SAVES", "mk4test.sna")
                assert os.path.exists(sna), "needs the .sna of the snapshot test"
                g, mem = mkz80.from_sna(open(sna, "rb").read())
                data = {"v1": mkz80.v1(g, mem), "v3": mkz80.v3(g, mem), "v3raw": mkz80.v3(g, mem, False)}[name]
                open(os.path.join(drive, "ZX", "test", f"snap_{name}.z80"), "wb").write(data)
                t.run("load", f"/ZX/test/snap_{name}.z80", "frames", "5", "shot", shot(name + ".ppm"))
                test_program_ran(read_ppm(shot(name + ".ppm")))
            return f

        def app():
            out = t.run("app", "wait", "300", "key", "down", "key", "enter", "wait", "300", "key", "down",
                        "key", "enter", "wait", "8000", "shot", shot("app_game.ppm"), "long", "wait", "300",
                        "shot", shot("app_menu.ppm"), "key", "esc", "wait", "300", "key", "esc", "wait", "300",
                        "key", "up", "key", "enter", "wait", "300", "key", "enter", "wait", "300", "end")
            assert "plat_quit" in out, "Konec did not quit"
            test_program_ran(read_ppm(shot("app_game.ppm")))
            menu = read_ppm(shot("app_menu.ppm"))
            assert pixel(menu, 240, 40)[2] > 100, "menu: no highlighted first row"

        print("host tests:")
        t.check("48K boots", boot48)
        t.check("128K boots", boot128)
        t.check("TAP, instant load", tape("mk4test.tap"))
        t.check("TZX, instant load", tape("mk4test.tzx"))
        t.check("TZX turbo block", tape("mk4turbo.tzx"))
        t.check("TAP through the ROM loader (real timing)", tape("mk4test.tap", "instant", "0", frames="2500"))
        t.check("quick save / load (.sna)", snapshot)
        t.check(".z80 v1 (compressed)", z80("v1"))
        t.check(".z80 v3 (compressed)", z80("v3"))
        t.check(".z80 v3 (uncompressed pages)", z80("v3raw"))
        t.check("firmware UI: browser, game, menu, quit", app)
        print(f"{t.passed} passed, {t.failed} failed")
        return 1 if t.failed else 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
