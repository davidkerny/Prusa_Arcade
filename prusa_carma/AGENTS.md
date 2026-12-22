# AGENTS.md: prusa_carma

Carmageddon (Dethrace + BRender 1.3.2 software renderer) for Prusa printers with an xBuddy
board (STM32F427, 192 KB SRAM + 64 KB CCM, 1919 KB flash for the firmware, ILI9488 on SPI6,
knob, GT911, beeper, USB-A host). The game's firmware (one race, unpacked from a snapshot that an
emulated CPU made on a PC), the PC test it is profiled with, and a render demo firmware (BRender
alone). Start with
HANDOFF.md (state, plan), DETAILS.md (numbers), MEETINGS.md (decisions and RAM options per
version), SAFETY.md (claims of the firmware); HISTORY.md holds the plan up to 0.0.8. A new
session: HANDOFF.md's "Resume here" first (one page: state, next steps, commands, how to keep a
session cheap); the rest only where the task needs it. Reading the lot first is how you burn the investor's
money before touching a single line, you animal.

## Layout

| Path | What |
|---|---|
| `engine/dethrace/` | Dethrace `776c14c` (`DETHRACE/` game, `harness/` its platform glue, `S3/` sound); edits `#ifdef PRUSA_CARMA` |
| `engine/brender/` | BRender 1.3.2 fork `d874c6f`: `core/`, `drivers/softrend`, `drivers/pentprim`, `drivers/virtual_fb`, `x86emu/`; edits `#ifdef PRUSA_CARMA` |
| `engine/inih/`, `engine/UPSTREAM.md` | ini parser (harness); sources, commits, what was left out |
| `platform/xbuddy/` | board code from prusa_duke3d, unchanged but `xbuddy.ld` (this folder's memory split) |
| `third_party/cmsis`, `third_party/tinyusb` | device headers; USB host (from prusa_duke3d) |
| `port/carma_tune.h` | the printer's cuts as compile-time switches (skid marks, pedestrians, opponents, scratch), upstream defaults |
| `port/carma_port.h`, `mem_track.c` | engine <-> platform hooks; `carma_alloc()` for every engine allocation (per-class statistics with `CARMA_MEM_CLASSES`, the PC builds) |
| `port/host_main.c`, `plat_host.c`, `os_host.c`, `script.c`, `key_names.h`, `host_probe.c` | the PC test: main, headless tHarness_platform, OS layer (refuses writes), test scripts, `game` lines (kills, blood) |
| `port/net_null.c`, `smack_null.c` | no network play, no Smacker videos (all game builds) |
| `port/arm_probe.c`, `tools/arm_probe.ld`, `tools/static_ram.py` | ARM size probe of the whole game (not a firmware) |
| `port/xb_demo.c`, `xb_controls.c`, `demo_scene.c`, `br_host_null.c` | the render demo firmware: printer main, USB keyboard state, the scene (also on the PC), BRender host-image stubs |
| `port/xb_boot.c`, `xb_plat.h`, `xb_dispatch.c`, `xb_heap.c`, `xb_syscalls.c`, `xb_log.c`, `xb_game.c`, `xb_game_io.c`, `printer_view.c` | the game's firmware (HANDOFF.md, Resume here) |
| `tools/printer/` | its linker script, `build_image.py`, `boot_test.py` (an emulated xBuddy), `play.txt`, `menu.txt` and `time_limit.txt` (the boot test's players), `printer_code.txt` / `printer_ram.txt` (what only the printer's half needs), `callees.py` / `not_in_race.txt` (code the race could call though no drive did), `pointers.py` / `not_called.txt` (code only a pointer in the image leads to: in it, or excused) |
| `port/host_monkey.c` | the PC test's random driver (`carmahost --monkey SEED --race-frames N [--endless]`), and the drives with a purpose: `--play powerups`, `laps`, `peds`, `cars`, `water`, `chase` |
| `tools/render_test/` | synthetic BRender scenes (`render_test.c`, `golden.txt`), the demo on the PC (`demo_host.c`), run comparison (`compare.py`), the M4 build's Linux shim (`m4_linux.c`), instruction counts (`m4_count.py`) |
| `tools/emu/`, `port/emu_posix.c` | the game on an emulated M4 (`make emu`, Unicorn runner `run.py`, `emu.ld`): instruction counts, machine snapshots, the RAM/flash split by profile (`make_profile.py`), statics and code splits (`flashdata.py`, `racecode.py`), the C library's reachable code (`libreach.py`), the flash data laid out again (`pack_flash.py`, `linkgraph.py`), what no race reaches (`unused.py`), random drives the image was not made with (`more_drives.py`), the RAM budget before 0.0.9 (`ram_budget.py`) |
| `tools/data/` | data steps for the printer's budget: `pixfile.py` (pixelmap files), `halve_textures.py` (`make demo-data-half`) |
| `tools/gen/` | generators of committed engine tables (`pretok_index.py` -> `engine/brender/core/inc/pretok_index.c`) |
| `tools/host_test/`, `tools/unit_test/`, `tools/pack_bbf.py` | game test scripts (`boot`, `peds`, `lomem`, `lomem_crash`), contact sheet, write and code reports (`write_report.py`, `code_report.py`), `page_align.py`; unit tests; `.bbf` packer |

If you cannot find something, it is in this table; if it is not in the table, you have probably invented it,
you pisshead.

## Commands

```bash
make bbf                          # render demo firmware: build/prusa_carma-<printer>-<version>-renderdemo[-x87double].bbf
make bbf-xl                       # ... the XL's
make unit-test                    # script parser, token table, board logic
make render-test demo-test        # BRender scenes against golden.txt; the demo with the printer's heap
make qemu-render-test             # the scenes as ARM code under qemu-arm
make m4-render-test               # ... built exactly as the firmware: software double calls counted, callers named
make m4-count                     # instructions per frame of that build (M4COUNT_BLOCKS=20: hottest blocks)
make host                         # build/host/carmahost
make host-pages                   # ... every static variable on its own page (write tracking per variable)
make host-cov                     # ... recording the functions a race enters (code_report.py)
make demo-data                    # unpacks data/carmdemo.zip into build/data/carmdemo
make demo-data-half               # ... and a copy with the textures at half size (carmdemo-half; not needed since 0.0.10)
make DATA=<folder> host-test      # <folder> holds DATA/ (the demo unpacked above, or the full game);
                                  # game/mem/write lines, build/host/<script>/write_report.txt
make arm-probe                    # build/arm/report.txt: flash, static RAM, biggest symbols
make emu                          # build/emu/carma.elf: the game for the M4F with semihosting
make DATA=<folder> EMU_PYTHON=<venv python with unicorn, capstone> [EMU_COUNT=1001-1010] emu-test
make DATA=build/data/carmdemo EMU_PYTHON=... snapshot-check   # the snapshot builder's whole path, 0 misses
make game-bbf                     # the game's firmware from it: build/prusa_carma-<printer>-<version>.bbf
make XL=1 DATA=... EMU_PYTHON=... snapshot-check game-bbf   # the same for the XL: build/printer-xl, build/snapcheck-xl
make EMU_PYTHON=... boot-test     # ... on an emulated board; BOOT_ARGS="--monkey 7 --frames 300", "--align 60 --frames 64", "--monkey 52 --endless --frames 1300" (minutes of driving, the race heap printed),
                                  # "--finish laps" (peds, cars), "--powerups --frames 800", "--water", "--chase"; XL=1: an XLBuddy
                                  # "--play tools/printer/time_limit.txt --finish clock --restarts 2 --frame-ms 200 --frames 700": the original time limit
python3 tools/emu/more_drives.py build/data/carmdemo 200 250   # after snapshot-check: 51 random drives it has never seen; 0 misses
python3 tools/host_test/race_heap.py BYTES LOG...   # carmahost --alloc-log drives through the printer's race heap (in snapshot-check)
```

Needs gcc with 32-bit support (gcc-multilib), arm-none-eabi-gcc + newlib; for
`qemu-render-test` gcc-arm-linux-gnueabihf and qemu-user (HANDOFF.md, Environment). If a command is missing,
install it; crying into your škopek has never compiled anything.

## Hard rules

- Game data may be in the repository while the game is developed (Kerny's decision, Dec 2026;
  HANDOFF.md, Decisions): `data/` (`data/carmdemo.zip` as downloaded, unpacked by
  `make demo-data` into `build/`). No `.bbf` or other build output in git (firmware goes to
  Releases). A binary committed to git stays there for ever, like a tattoo of your ex on your arse.
- Engine edits only under `#ifdef PRUSA_CARMA` (or the `CARMA_CONST` / `BR_CARMA_CONST` /
  `X86_LOCAL_REGS` macros, empty without it), so upstream behaviour stays readable; list
  bigger ones in CHANGELOG.md. A table made `const` needs proof that nothing writes it: the
  compiler with warnings on every file that sees it (`-Wdiscarded-qualifiers`: a `memcpy`
  into it shows up there), a grep for casts and `mem*`/`str*` destinations, and a test that
  runs the code (callbacks get non-const pointers: BRender's custom converters write template
  entries, only `make render-test` caught it); `tools/unit_test/token_test.c` for changed
  access patterns. A write to a `const` table is a fault on the printer (flash), a crash on
  the PC test. A renderer change keeps `make render-test` (CRCs) or
  explains each changed frame and updates `golden.txt` with `make render-golden`; compare the
  pictures with `tools/render_test/compare.py` (a run before the change against after it).
  `qemu-render-test` and `m4-render-test` must give the same CRCs (no fused multiply-add:
  `FP` in the Makefile). Any change in BRender's arithmetic: `make m4-render-test` (no new
  software double calls, `x87_tag_misuse` 0); a speed change: `make m4-count` before and after
  (DETAILS.md, Speed). `X86_LOCAL_REGS` only in a function that sets each register before
  reading it, nobody reads registers or flags it leaves, and no FPU macro in it (it would not
  compile); check `-Wmaybe-uninitialized` on the file and the CRCs against
  `-DCARMA_GLOBAL_REGS` over many frames (`render_test - 256`). A transliterated loop or x87
  sequence rewritten in C stays bit-exact and keeps the original in `#else` behind a switch
  (`CARMA_X86_SPANS`, `CARMA_X87_SETUP`): compare both builds over many frames (HANDOFF.md,
  phase E); a scene for every rasteriser path changed (new scenes' golden CRCs come from the
  original code). "Looks fine to me" is not a test, it is what a man says about his rash.
- Every new static buffer or table in RAM costs: rerun `make arm-probe` (game) and check
  the firmware's `--print-memory-usage` (demo); update DETAILS.md's numbers.
- Board rules (as prusa_duke3d's AGENTS.md and SAFETY.md): never touch I2C2 EEPROM, SPI5
  xFLASH, flash erase/program, OTP writes, backup SRAM, GT911 config; heaters off and steppers
  disabled first thing; fans as the idle official firmware; USB host for mice and keyboards
  only. `platform/xbuddy/` stays unchanged (copy fixes from the other games, don't fork).
  Every claim in SAFETY.md has a grep or test over everything compiled; rerun after a change. Heaters before
  jokes: a game may kill pedestrians, not the household.
- No file writes on the printer (`_open()` refuses); the PC test refuses them too.
- VERSION < 1.0. Reproducible builds (no `__DATE__`).
- One folder per game: never edit other game folders from this folder's work.
- Docs: English, terse; update CHANGELOG.md, DETAILS.md, HANDOFF.md. Every development version
  gets its section in MEETINGS.md (Kerny's decisions, printer results, open questions and the RAM
  saving options with their sizes and status). Terse means terse: nobody wants your life story, save it for
  the night bus.

## The docs' voice (Kerny, 22 Dec 2026)

The docs of this folder are in **English with a Brno hantec accent**: what a foul-mouthed bloke from the
štatl tells you over his fourth škopek after a shift, and he happens to know the firmware by heart. Crude,
swearing, black humour, jokes in bad taste, Brno in every other comparison. New docs get written that way,
old ones get a joke where a really peppery one comes to mind; a page of forced ones is worse than none.

- **The facts stay sober.** Numbers, commands, file names, code spans, table cells, headings, links and who
  decided what: untouched, correct, easy to find. The joke goes beside the fact, never in place of it.
- **SAFETY.md**: a claim must read the same to somebody with no sense of humour at all. Jokes in sentences
  of their own, never inside a claim, a check or a "how to get back".
- Hantec words where the meaning shows from the sentence: šalina (tram), štatl (the city), Prýgl (the
  reservoir), hokna (work), škopek (beer), love (money), betálné (great), čurina (fun), gómat (to get it),
  čórnout (to nick), cajzl (somebody from Prague), rožnout (to switch on), zoncna (the sun). README.md has
  the glossary.
- Brno to draw on: the clock on náměstí Svobody that looks like a dildo and nobody can read, the "dragon" in
  the Old Town Hall that is a stuffed crocodile, Jošt's horse seen from below, the mummies under the
  Capuchins, the dungeons under Špilas (Špilberk, for the cajzli), the railway station they have been moving for a hundred years, the night
  buses that all leave at once, blue-green algae in the Prýgl, the D1, Mendel's peas, the noon bells that
  ring at eleven and fooled the Swedes, Zetor, the Masaryk circuit, Starobrno.
- Who gets it: the engine, the hardware, 1997, Prague, Brno, printers, ourselves, the pixel pedestrians. Not
  people for their origin, faith, skin, sex, health or orientation, and no real living person.
- Commit messages, code comments, error texts and file names stay plain English.

## Who does what (Kerny, 22 Dec 2026)

Kerny is the investor and stakeholder, the main session is the CEO: it decides, designs, reviews and merges.
Menial work (docs, sweeps, bulk edits, long test runs to read) goes to cheaper models with a narrow brief, a
worktree of their own and a check that a script can run; nobody spawns an agent for what three commands do.
