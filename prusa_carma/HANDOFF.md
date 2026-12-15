# HANDOFF: prusa_carma

Version 0.0.1 (`VERSION`), Dec 2026. **In development, nothing runs on a printer.** Goal:
Carmageddon (Dethrace engine, BRender software renderer) as a standalone firmware for the
xBuddy printers like the other games here. Read AGENTS.md (rules, layout) and DETAILS.md
(numbers) too.

## State

Done (0.0.1):
- Dethrace `776c14c` + BRender fork `d874c6f` vendored in `engine/` (unmodified first commit,
  `engine/UPSTREAM.md`); our engine edits under `#ifdef PRUSA_CARMA`.
- Own build (`Makefile`), no CMake: `make host` = the game on a PC without a window, 32-bit,
  ASan/UBSan (`port/host_main.c`, `port/plat_host.c`: virtual time, scripted keys,
  PPM shots); heap accounting per memory class (`port/mem_track.c`, every engine
  allocation); no network (`port/net_null.c`), no Smacker (`port/smack_null.c`).
- `make arm-probe`: the engine for Cortex-M4F with empty board stubs (`port/arm_probe.c`),
  size report (`tools/static_ram.py`). **Flash 906 KB of 1919 KB; static RAM 296 -> 198 KB**
  of 255.75 KB by making tables const and shrinking buffers (DETAILS.md, Static RAM).
- `make unit-test`: script parser; BRender token table equals upstream's.
- Not done: **no run with game data yet** (below), no board code, no data converter.

## Game data (needed next)

Not in git, never. The freeware Carmageddon demo (`carmdemo.zip`,
`https://rr2000.cwaboard.co.uk/R4/PC/carmdemo.zip`, linked from Dethrace's README) or the
`DATA/` folder of an owned copy (GOG: Carmageddon Max Pack). The cloud session that wrote
0.0.1 could not fetch it: the host is allowed in the "Prusa_Arcade" cloud environment, but
the site's bot protection (o2switch "badbots") answers 403 to curl, and spoofing a browser was
refused. Ways: Kerny downloads it in a browser and puts it where the session can read it, or
approves that request. Unzip outside the repo (e.g. `../../data/carma/`), then
`make DATA=<folder that holds DATA/> host-test`.

Per Dethrace's harness the demo is detected by `DATA/RACES/CITYB3.TXT` without
`DATA/RACES/CITYA1.TXT`; it ships no KEYBOARD.COK (tables built in), no cut scenes.

## The plan

Phases; each ends with numbers in DETAILS.md and a commit. A printer only from phase D.

**A. PC test and measurements (done but the data run).**

**B. Run the demo on the PC and measure (next).**
1. `make DATA=... host-test`. `tools/host_test/boot.txt` is a guess (RETURN every 4 s, then
   UP): fix the frames and keys from the shots (`build/host/boot/*.png`, contact sheet
   `build/host/boot-sheet.png`) until it reaches a race and drives; the key map comes from
   the data. Add scripts: a lap, a crash, pedestrians, the mirror, a race end.
2. Read the "mem" lines: heap peak in the menus and in the race, per class (models,
   pixelmaps, vertices, faces, prepared models, kMem_* of the game). That is the real
   budget question; static RAM (198 KB) is the smaller half.
3. "datafile stack peak" (printed at the end) must stay well under 64, else raise
   `DFSTACK_MAX` in `engine/brender/core/fw/datafile.c`.
4. Note per track: files and sizes it loads (`DRfopen` log in the PC test is an easy add).

**C. Fit the heap (the hard part).** Ideas, to be ranked by B's numbers:
- Read-only data in flash, read in place: models (vertices, faces), pixelmaps (textures,
  shade tables, fonts), materials. A PC converter (`tools/`, like prusa_duke3d's pack or
  next-hack's MCU layout) writes them pre-parsed with flash addresses, the loaders
  (`BrModelLoad`, `BrPixelmapLoad`, `DRPixelmapLoad`, `LoadTrack`) take them from there.
  BRender's `BrModelUpdate`/prepare output (prepared faces/vertices) precomputed too.
- Only one race track and the cars of that race in a build (the demo has one track).
- Screens: one 8-bit back buffer instead of three (`PDAllocateScreenAndBack`), the 3D view
  smaller than 320x200 or rendered in horizontal strips with a strip-sized z-buffer (a full
  320x200 16-bit z-buffer is 125 KB); no rear-view mirror (second render + buffers).
- Car crush (`crush.c`, kMem_crush_data, undamaged vertex copies): the player's car only, or
  deltas. Fewer pedestrians, opponents, skid marks, smoke, sparks (static arrays above).
- FLIC menus (`flicplay.c`, kMem_flic_data): play from flash, no RAM copy; or simpler menus.
- `gMain_flic_list` (13 KB initialised): split the constant part (names, positions) from
  the run-time part; `gProgram_state` 13.5 KB: check what is big.
- The heap statistics in `port/mem_track.c` are host-sized (5 KB): a small version for the MCU.

**D. Printer.** Board code from `../prusa_duke3d/platform/xbuddy/` (the newest: USB host,
safe state, display, touch, knob, fans, LEDs) copied unchanged into `platform/xbuddy/`,
`port/xb_main.c` for this game. Display: palette (256 x RGB666) + 8-bit lines pushed as
RGB666, 320x200 centred (37 ms) first. Data: appended to the image like prusa_duke3d
(`tools/attach_data.py`; the user builds the `.bbf` from their own data) or from the USB stick
into a flash cache like prusa_quake (then Releases can carry the firmware alone). Decide by
C's data size. SAFETY.md claims and greps as in prusa_duke3d before the first `.bbf`.

**E. Speed.** Count which pentprim rasterisers the game really uses (a counter in
`match.c`'s `renderBegin`) and write those few in plain C with float setup (the x87
emulation in `long double` is software double on the M4F); single-precision maths in the
game (DETAILS.md, Double precision); `-O2` for the renderer, hot data in CCM; measure fps
under qemu or on the printer.

**F. Controls and polish.** Knob = steering, touch zones = throttle/brake (or the knob
click), USB keyboard and gamepad through TinyUSB HID (prusa_duke3d's `usb.c`,
ZX_Spectrum_Emulator's gamepad parser). Beeper for engine/crash sounds.

## Where things are

| What | Where |
|---|---|
| Our engine edits | `grep -rn PRUSA_CARMA engine` (allocators, platform hook, const tables, small buffers) |
| Allocation hook | `engine/dethrace/DETHRACE/common/drmem.c` `DRStdlibAllocate`, `engine/brender/core/std/stdmem.c` |
| Screens and depth buffer | `engine/dethrace/DETHRACE/pc-all/allsys.c` `PDAllocateScreenAndBack`, `common/graphics.c`, `common/init.c` |
| Track loading / rendering | `common/world.c` `LoadTrack`, `common/brucetrk.c` |
| Cars, crush | `common/car.c`, `common/crush.c`, `common/loading.c` `LoadCar` |
| Main loop | `common/mainloop.c`, `common/structur.c` `DoProgram` |
| Rasteriser selection | `engine/brender/drivers/pentprim/match.c` |

## Environment (cloud session)

`apt-get install gcc-multilib gcc-arm-none-eabi libnewlib-arm-none-eabi` (Ubuntu 24.04:
arm-none-eabi-gcc 13.2.1). The other games used 16.2.0; nothing here depends on the
version yet. Pillow for the contact sheets is preinstalled.

## Open questions

- Licence: Dethrace's LICENSE is GPL v3, its README adds "non-commercial use only" and "only
  with assets from an owned copy of Carmageddon". Fine for this repo (nothing sold, no
  data); confirm with Kerny before the first release.
- Can converted demo data go into Releases (like prusa_quake's shareware PAKs)? Unknown:
  the demo's licence terms were not checked. Until then the user builds or copies it.
- Is 320x200 with the 3D view under the dashboard fast enough, or a smaller window?
  Decide in phase E with real numbers.
