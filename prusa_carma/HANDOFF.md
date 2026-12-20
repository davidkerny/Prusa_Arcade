# HANDOFF: prusa_carma

Version 0.0.8 (`VERSION`, work in progress), Dec 2026. **No game on the printer yet.** Goal: Carmageddon (Dethrace
engine, BRender software renderer) as a standalone firmware for the xBuddy printers like the
other games here. What exists: the game on a PC test (it runs the freeware demo: menus, a
race), size, RAM and speed work on the engine, and a **render demo firmware** (BRender on the
printer, synthetic scenes, frame times on screen).
Read AGENTS.md (rules, layout), DETAILS.md (numbers), SAFETY.md (claims) too.

## Resume here (next session; 0.0.8, work in progress, 20 Dec 2026)

A one-page start: read this, then the budget table (The plan, C); DETAILS.md only for a number.

**Where it stands** (cut configuration, `make snapshot-check`: both drives restore with 0 misses):
the printer image would be ~2.76 MB (flash data 2.01 MB, code 362 KB, constants 229 KB, flash
statics 153 KB) against 1 965 KB (1919 KiB): ~780 KB over; RAM 265.5 KB (game heap 130 KB at the
race start + 5.3 KB allocated in it, written statics 42.4 KB + 3.1 KB of the C library, 3D buffers
67.5 KB at 192x120, stack 14.1 KB (12.1 KB measured), board 3.1 KB) against 255.75 KB: 9.8 KB over
(`tools/emu/ram_budget.py`, the end of `make snapshot-check`; MEETINGS.md has the table). A race frame on the M4 ~8.8 M instructions (~68 ms by the model). PC races, the emulated
M4 and the render tests all run.

**Milestones of 0.0.8** (phase C, Dec 2026; CHANGELOG.md): the snapshot builder (machine
snapshot of a loaded race, heap/statics/code split into RAM, flash and left out, `make
snapshot-check`); flash data 3.18 -> 1.98 MB in eleven cuts (stored states' caches in RAM tables,
no edge indices, headerless flash blocks, normals in bytes, the track's models compacted, the
PC's screens and two full-screen pictures out, stored primitive states shortened, the registry,
list entries and most names out, UVs and positions in 16 bits); RAM rules for shrapnel and oil
spills; switches for oil spills, the state stack and light slots. Since 20 Dec 2026: pedestrians in
two parts (what only loading sets in flash, -11.2 KB of RAM), groups of at most 128 vertices (the
renderer's scratch 17.3 -> 8.7 KB and bounded), the face list at 100 entries and 8 pieces of debris
(-4.8 KB), the car specs' headup slots and parts data out of the specs (-7.0 KB), the opponents'
table in flash (-5.1 KB), the AI tables sized for 2 opponents and no cops (-4.9 KB), headup texts of
64 characters (-3.6 KB), groups of 64 vertices (-4.3 KB), the C library's
unreachable code out of the image (-47 KB of flash, `libreach.py`), the race's stack measured
(`run.py --stack-mark`: 12.1 KB).

**Printer numbers (Dec 2026, DETAILS.md, The render demo on a printer):** the demo renders a
256x128 frame in 5.1-16 ms (float) and pushes it in 18.8 ms, one after the other; the model is
good to about +-20 %. The race frame (~55-70 ms of CPU at 320x200) plus a 320x200 push (~37 ms)
would be ~10 fps: the 3D window size, a push overlapped with the next frame (DMA, a second 8-bit
frame in RAM) and pushing only what changed decide the frame rate.

**3D window: 192x120** (Kerny, Dec 2026: 160x100 too small, 192x120 a bit small but well
playable at ~20 fps). The game's own screen size step 4 gives it (`SetScreenSize(4)`; the low
memory mode starts at step 2, 256x160); preview: `SCRIPTS=view192 make DATA=build/data/carmdemo-half
host-test` or the script `tools/host_test/view192.txt` (`screen N` step). Shown 1:1 inside the
game's 320x200 screen the push is ~13 ms a frame (~20 fps); doubled to 384x240 it fills more of
the 480x320 display but the push grows to ~53 ms (~11 fps, ~19 at best with a DMA overlap).

The final layout (1:1, 1.5x or 2x on the display) and the frame rate are decided once the game
runs on the printer (Kerny, Dec 2026): phase D's display path takes the scale as a switch.

**RAM options and Kerny's decisions are kept per version in MEETINGS.md** (the meeting notes:
the RAM budget, what was done, what is open, what is his call).

**Next, in order:**
1. RAM, the last 9.8 KB (MEETINGS.md has the list with sizes): Kerny's content cuts (one
   pedestrian in 5: ~10 KB; one opponent: ~8 KB; USB out: 2 KB); the printer's allocator without
   newlib's `malloc` (~1.5 KB, phase D); the state stack at 5 levels (-1.4 KB, no spare). Then the
   printer's real memory map in the emulator (SRAM 192 KB, CCM 64 KB: the depth buffer and the
   stack in CCM, which DMA cannot read; the colour buffer, heap and statics in SRAM).
2. Flash: a compact plane equation (16 -> 12 B a face: int16 normal + float d; softrend culling and
   flat lighting, Dethrace collision read it; ~38 KB). Done since: the game's code at `-Os`
   (`EMU_DR_OPT`, -25 KB), the C library's unreachable code out (-47 KB; the printf family stays,
   the race's `sprintf` and debug prints use it, so a small `printf` would save ~15 KB at most).
3. The last ~0.8 MB of flash is Kerny's call: the external flash for data read rarely (headup
   pictures, flames, the cops' sprites) or data cuts (fewer pedestrian kinds, quarter textures).
4. Phase D: the printer's memory map and firmware that restores the snapshot image; in it the
   display push by DMA overlapping the next frame, the headups pushed only when they change, the
   3D view's scale on the display (1:1, 1.5x, 2x) as a switch, to pick on the printer, and the
   controls without USB (MEETINGS.md, Controls: the touchscreen's left part as the PC's up and
   down arrows, throttle above and brake/reverse below, its right part recovery and repair for
   now (refined once playable), the knob for steering and the handbrake, the knob held 4 s for
   the game's menu; no knob-held-10-s bootloader jump in the game, Kerny: the reset button
   by the display is the way out, the bootloader flashes from USB on every start).

**Commands** (a fresh container; the emulator's venv does not survive one):
`python3 -m venv /tmp/venv && /tmp/venv/bin/pip install unicorn capstone`; `make demo-data
demo-data-half` (from `data/carmdemo.zip`); `make DATA=build/data/carmdemo host-test` (~3 min);
`make render-test m4-render-test qemu-render-test unit-test` (~5 min); `make
DATA=build/data/carmdemo-half EMU_PYTHON=/tmp/venv/bin/python snapshot-check` (~10 min, ends with
"misses in all drives: 0"); speed: `make DATA=build/data/carmdemo EMU_PYTHON=/tmp/venv/bin/python
EMU_COUNT=1001-1010 emu-test` ("m4frames" line).

**Cheaper sessions:** run `snapshot-check` in the background and read only its last lines; judge
a drive by its contact sheet (`build/host/<script>-sheet.png`), not by single screenshots;
measuring aids instead of new code: `-DCARMA_PREP_STATS` (prepared models), `-DCARMA_PIX_STATS`
(pixelmaps with allocation numbers), `carma_mem_seq()` (a pointer's block), the "protect" lines of
`run.py` (pc and lr of a miss: `arm-none-eabi-addr2line -f -e build/snapcheck/emu/carma.elf`),
the "libmiss" lines of `libreach.py --check` (with the chain that reaches the library member),
`-DCARMA_SCRATCH_STATS` (the biggest group drawn), the `pedfields` lines (bytes of the pedestrian
array a race changes: the same probe works for any array of the game).
A change to what a race reads in collision (positions, planes) changes the scripted races: judge
them by plausibility, not by equal kill counts.

## Status in short (0.0.8 work in progress, 20 Dec 2026)

| | |
|---|---|
| Game on the PC | **runs the freeware demo** (`data/carmdemo.zip`): menus, a race, driving, pedestrians and blood (`game` lines), no sanitizer error; heap 2.5 MB in the menus, **8.5 MB in a race, 4.5 MB in the game's low memory mode** (DETAILS.md) |
| Game on an emulated M4 | **runs** (`make emu`, `tools/emu/run.py`, Unicorn): menus and a race; **~9 M instructions a race frame** (~70 ms at 168 MHz by the model), 6.2 M with affine walls and no fog (DETAILS.md, Speed of the game) |
| Game on the printer | no, but the way is shown in the emulator: a **machine snapshot** of the loaded race (registers, RAM image) with the heap, the static variables and the code split into what the race writes (RAM), what it only reads (flash) and what only loading needs (left out); restored with everything else read-only or gone, two different drives play on with 0 misses (`make snapshot-check`). Cut configuration (`tools/emu/snapshot_check.sh` `CUT`: half textures, 12 skid marks (blood kept longest), one pedestrian in 4, 2 opponents, solid shadow, static non-car objects, 4 oil spills, a 6-deep state stack with 4 lights, groups of at most 64 vertices, a 100-entry face list, 8 pieces of debris, headup texts of 64 characters, AI tables for 2 opponents and 1 cop; pedestrians, car specs and the opponents' table split by default): RAM 42.4 KB statics + 3.1 KB C library + 130 KB heap (+ 5.3 KB allocated in the race) + 67.5 KB 3D buffers + 14.1 KB stack (12.1 measured) + 3.1 KB board: 265.5 KB of 255.75 (`ram_budget.py`); flash 2.01 MB of data + 591 KB code and constants + 153 KB statics against 1919 KB (The plan, C: the budget table) |
| Render demo firmware | builds (`make bbf`: 4 printers x 2 variants, reproducible; no XL for now, `make bbf-xl`); **not run on a printer yet** |
| Renderer speed, M4 build (`make m4-count`, rough estimate at 168 MHz; 320x200, ~285 small triangles) | flat 6.6 ms, Gouraud 7.1, 2^n textures 9.2-11.4, odd-sized (AWTM) 18-20, perspective 29-31 ms per frame; 0.0.3: 19-60 ms. **On a printer** (0.0.8, 256x128): 5.1-16 ms, display push 18.8 ms (DETAILS.md) |
| Whole game on the ARM probe | static RAM 144 KB of 255.75 KB (296 KB at the import; 8.4 KB of it the stored-state cache table since Dec 2026), flash 921 KB of 1919 KB |
| Tests | `render-test`, `qemu-render-test`, `m4-render-test` (80 frames, the three builds bit-identical), `unit-test`, `demo-test`, `arm-probe`, `bbf`, `host-test` (4 scripts), `emu-test`, `snapshot-check` (0 misses, no reachable library code out of the image, the race's stack): all pass |
| Waiting for Kerny | the demo's numbers from a printer (Next steps 1); a decision on the screen size and the HUD (The plan, C: the back screen) |

## Decisions (Kerny)

- **Pedestrians stay, and running them over must show blood** (Dec 2026). The game's gore mode
  stays on: `gProgram_state.sausage_eater_mode` 0 (the harness's `gore_check` stays 0, no
  `-sausage`). Dethrace's "zombie version" would load `BORING.TXT` instead of `PEDESTRN.TXT`,
  the "geb" instead of the "gib" pixelmaps, plain skid materials instead of blood and no
  cursor giblets. Keep: pedestrians (`pedestrn.c`, sprites from the data), their gibs
  (`BurstPedestrian`, `MungePedGibs`, `gPed_gibs[30]`), blood trails from the wheels
  (`BloodyWheels`, `GIBSMEAR` skid marks in `skidmark.c`). (`SmudgeCar` in `spark.c` is not
  blood: soot from the smoke of a burning car.) Fewer pedestrians at a time is fine if RAM
  needs it, none is not. Checked on the PC (Dec 2026): the demo runs in the gore mode
  (`PEDESTRN.TXT`, `BIGGIBS*.PIX`, `GIBSMEAR` read); the PC test's `game` lines count kills,
  frames with gibs in the air, frames with blood trails and with bloody tyres
  (`port/host_probe.c`): `peds.txt` 4 kills, gibs in 317 frames, blood trails in 399, bloody
  tyres in 194; `lomem.txt` (the low memory mode, phase C) 1 kill, gibs in 78 frames, blood
  trails in its last 100 (`build/host/<script>-sheet.png` for the pictures; numbers since the
  shared `rand()`, `port/carma_rand.c`: before it, 10 and 5 kills).
- **No XL builds at the start** (Dec 2026): `make bbf` packs MK4, MK3.5, CORE One and CORE One
  L only; `make bbf-xl` still builds the XLBuddy image, the board code keeps it
  (`platform/xbuddy`, unchanged) and `make unit-test` its safe state.
- **The rear-view mirror can go** (Dec 2026): no second render, no mirror buffers
  (`graphics.c`, `gMirror_on__graphics`).
- **Game data may be kept in the repository while the game is developed** (Dec 2026):
  `data/carmdemo.zip` as downloaded (`data/README.md`). The repository-wide rule in the top
  README (no licensed game data) stays as it is for now; Kerny settles it before the final
  release.

## State

Done:
- Dethrace `776c14c` + BRender fork `d874c6f` vendored in `engine/` (unmodified first commit,
  `engine/UPSTREAM.md`); our engine edits under `#ifdef PRUSA_CARMA` (`grep -rn PRUSA_CARMA engine`).
- `make host`: the game on a PC without a window, 32-bit, ASan/UBSan (`port/host_main.c`,
  `plat_host.c`: virtual time, scripted keys, PPM shots; `os_host.c` refuses file writes);
  heap accounting per memory class (`port/mem_track.c`); no network, no Smacker.
  **Runs the freeware demo** (Dec 2026): `make demo-data`, `make DATA=build/data/carmdemo
  host-test` (`tools/host_test/boot.txt`: menus, race, driving; heap, rasterisers and peaks
  per `mem` step in `build/host/boot/run.log`).
- `make arm-probe`: the whole game for Cortex-M4F with board stubs: flash 922 KB of 1919 KB,
  **static RAM 296 -> 136 KB** of 255.75 KB (DETAILS.md, Static RAM): tables nothing writes are
  `const` (0.0.6: Dethrace's menu screens, keyboard and layout tables, BRender's fonts, export
  tables, datafile descriptions, templates; `CARMA_CONST` / `BR_CARMA_CONST`).
- BRender fitted for the MCU (all checked by the render test, CRC per frame unchanged):
  primitive tables and predefined tokens `const`; renderer object 199 -> 17 KB (state stack
  8, lights 8); no dense token maps (11.8 KB); datafile stack 64.
- Render tests without game data: `make render-test` (10 synthetic scenes over the
  rasterisers the game uses, CRCs in `tools/render_test/golden.txt`), `make qemu-render-test`
  (the same as 32-bit ARM code under qemu-arm), `make m4-render-test` (built exactly as the
  firmware, under qemu-arm: software double calls counted, callers named), `make demo-test`
  (the demo scene with the printer's heap). Since 0.0.4 all three builds draw bit-identical
  pictures and all check `golden.txt` (`-ffp-contract=off`; objects rebuild when their flags
  change, `build/*/.flags`).
- `make m4-count`: instructions per frame of the M4 build under qemu-arm (DETAILS.md, Speed):
  the yardstick for rasteriser work until a printer times the demo.
- **0.0.3: BRender's rasteriser setup without software doubles**: the emulated x87 in float
  with the magic-constant conversions done exactly in integers (`engine/brender/x86emu`):
  36 000-75 000 double helper calls per frame -> ~860 (roughly 10-21 ms -> 0.2 ms per frame of
  the demo scene at 168 MHz); pictures within 15 pixels of upstream's (DETAILS.md, Double
  precision).
- **Renderer speed (M4 build, `make m4-count`): 0.0.3 -> 0.0.7 -64 to -68 % per frame for
  flat, Gouraud and 2^n textured scenes, -51 % AWTM, -49 % perspective** (DETAILS.md, Speed).
  0.0.4: the transliterated span loops keep the emulated x86 registers and flags in locals
  (`X86_LOCAL_REGS`, `x86emu.h`); `BrTokenType` by a const table. 0.0.5: the span loops of the
  flat, Gouraud, 2^n and AWTM rasterisers in plain C (`CARMA_C_SPANS`, `common.h` helpers),
  the triangle setup `SETUP_FLOAT` and the first-scanline offsets in float C
  (`CARMA_C_SETUP`). 0.0.7: the perspective scanlines in plain C too. Each is bit-exact
  against the original (switches: `-DCARMA_GLOBAL_REGS`, `-DCARMA_X86_SPANS`,
  `-DCARMA_X87_SETUP`; CRCs identical over 2560 frames).
- **Render demo firmware** (`make bbf`, reproducible): `platform/xbuddy` (prusa_duke3d's board
  code, unchanged but `xbuddy.ld`), `port/xb_demo.c` + `port/demo_scene.c`, 256x128, colour
  buffer in CCM, depth buffer and heap in SRAM; SAFETY.md claims checked. Two variants:
  `-renderdemo` (float x87) and `-renderdemo-x87double` (upstream's). **Not yet run on a
  printer.**

## Next steps

1. **Done (Dec 2026): the render demo on a printer** (Kerny, 0.0.8, both variants; DETAILS.md,
   The render demo on a printer): float render 5.1-16 ms per 256x128 frame, the display push
   18.8 ms in every scene and not overlapped, float saves 5-7 ms a frame against x87double.
   The `m4-count` model holds to about +-20 % (pessimistic for perspective). Consequence: the
   game's frame rate is decided by the 3D window size and the display push (Next, below).
2. **Phase C: the flash data budget, then the remaining RAM cuts** (The plan, C). The whole
   snapshot path is one command: `make DATA=build/data/carmdemo-half EMU_PYTHON=<venv>/bin/python
   snapshot-check` (`tools/emu/snapshot_check.sh`, ~6 minutes: PC profiles of `lomem.txt` and
   `lomem_crash.txt` with the cuts, the split emulated build, snapshots and protected restores;
   it passes with 0 misses and prints the image's sizes). Next, by the budget table (The plan,
   C): the compact prepared-model format (the biggest step: 1.18 MB -> ~0.55 MB, at 0.85 MB
   now: normals in bytes, the track compacted; left are 16-bit UVs and positions and a compact
   plane equation: BRender `softrend` + Dethrace's collision code), the loaders' constants and
   a small `printf` (done since: the PC's screens out of the image, stored primitive states
   shortened, the registry, list entries and most names out of the image); more profile drives (a race end, a
   crash, wasted); then the printer's own memory map and firmware (phase D). The venv:
   `python3 -m venv <dir>; <dir>/bin/pip install unicorn capstone`.
3. Phase B leftovers: a script for a race end (the demo's timer) and a crash. The demo is in git
   (`data/carmdemo.zip`, added by Kerny: a session cannot fetch it, the site's bot protection
   answers 403).

## The plan

Phases; each ends with numbers in DETAILS.md and a commit.

**A. PC test and measurements: done** (but the data run).

**B. Run the demo data on the PC and measure.** Started Dec 2026 (DETAILS.md, The game with the
demo data).
1. Done: `make DATA=build/data/carmdemo host-test` reaches the race (RETURN every 4 s) and drives
   (numeric keypad: the demo's keys); `peds.txt` runs over pedestrians (script command
   `attract`: the game's own power-up effect). To add: a lap, a crash, a race end (the demo's
   timer ends it after ~30 s of driving unless kills add time).
2. Done: heap per class in the menus and the race, rasterisers per phase (`prims` lines),
   peaks (datafile stack 15 of 64, renderer state stack 5 of 8, lights 1 of 8).
3. Done: the files each phase reads, with sizes (`file`/`files` lines; DETAILS.md): a race
   reads 5.3 MB, the menus 3.6 MB.
4. Done: the runs repeat exactly (the game's seed comes from `carma_seed()`: 1, or `--seed N`);
   `game` lines (`port/host_probe.c`: kills, gibs, blood trails, bloody tyres, damage) at each
   `mem` step; `lomem.txt` (the low memory mode: `args -lomem`); write tracking
   (`--write-track`, `freeze`; `make host-test` runs every script with it and writes
   `build/host/<script>/write_report.txt`).

**C. Fit the heap (the hard part).** Measured Dec 2026 (DETAILS.md, The low memory mode and
what a race writes):
- **Base: the game's own low memory mode** (`-lomem`, `gAusterity_mode`): a race holds 4.5 MB
  instead of 8.5 MB (low-detail textures and track model, no pratcam, half the pedestrians, no
  cops, rigid cars), pedestrians and blood stay (`tools/host_test/lomem.txt`: kills, gibs,
  blood trails in its `game` lines). The printer build sets it (`gAustere_override`).
- **Write tracking splits that heap:** after loading, a race writes ~0.59 MB of it (0.17 MB of
  that the PC's screen and depth buffers) and never touches **3.9 MB** (textures 1.41 MB,
  prepared models 1.36 MB, BRender's per-material objects 0.33 MB, actors, materials, strings,
  headers). The printer: the written part in RAM, the rest read in place from flash.

So two budgets:
1. **RAM** (255.75 KB: static 136 KB today + the written heap + 3D buffers + stack). Static
   variables split the same way (`--write-statics`, `make host-pages`): a race writes 50 KB of
   them, 88 KB only during loading (flash in a snapshot). The written heap without the screens
   is ~0.42 MB (~0.33 MB without BRender's cache saves into read-only states). A sum for the
   printer: ~60 KB of written statics + the written heap + 3D buffers (256x128: 96 KB; 160x100:
   48 KB) + 16 KB stack must fit 255.75 KB, so the written heap has to come down to ~100 KB:
   fewer pedestrians (60-100) in a compact state, ~20 skid marks, 2 opponents, no shadow, a
   smaller 3D window (the game can shrink its view; the depth buffer then follows the window).
   Measured with switches (`port/carma_tune.h`; DETAILS.md): half-size textures, 24 skid
   marks, one pedestrian in 4, 2 opponents, the scratch freed at the start: ~170 KB of written
   game heap. Sum: ~50 KB statics + ~170 KB heap + 3D buffers + 16 KB stack: still ~50-75 KB
   over with a 192x120 window (colour 23 KB, depth 46 KB) and nothing for the 320x200 back
   screen (64 KB) the HUD is drawn into. Open question for phase D: a screen the size of the
   3D window (a third graf spec next to 320x200 and 640x480, the HUD laid over the 3D view,
   the depth buffer the same size; 160x100: 16 + 32 KB), or strips. Further cuts: the pedestrian array 81 KB (all
   270 updated every frame: fewer pedestrians, or a compact per-pedestrian state); 100 skid
   marks with a model each (~125 KB of models, vertices, faces, actors: 30 marks); stored-state
   cache saves on first draw (72 KB + 20 KB: keep those caches in a small RAM table for states
   in flash, or warm every material before the snapshot); 5 opponents' car specs 34 KB (2-3
   opponents); the shadow's scratch 28 KB (shadows off or a fixed small model); the renderer's
   state stack 16 KB (8 deep, the game needs 5); static `.bss` (DETHRACE's 123 KB: `gProgram_state`
   13.5 KB, `gFace_list__car` 10.8 KB, ...). The 3D buffers as in the render demo (256x128:
   colour 32 KB in CCM, depth 64 KB) or strips.
2. **Flash** (1919 KB for code and data; the code is ~0.92 MB now, but a race enters only
   332 KB of it: `make host-cov`, DETAILS.md): with a snapshot the loaders, menus, network play
   and the rest need not be in the printer's image (functions placed by the race's code profile:
   race code in the image, the rest in a region only the snapshot builder's emulator maps; a
   call into it on the printer is a fault with a clear message), leaving ~1.5 MB for data. The
   never-written data (3.9 MB at first, ~3 MB with half textures and the cuts) must shrink to
   that: textures at half size (1.41 MB -> 0.35 MB; most are 64x64, the
   rasterisers take 32x32), a compact prepared model (positions, UVs and normals in 16 bits,
   no edges or user words: ~1.36 MB -> ~0.5 MB; `softrend` reads `fmt_vertex` / `v11face`),
   BRender's per-material objects compact (0.33 MB: mostly identical copies of the renderer
   state), actors/materials/strings as they are. Less code helps too (the rasterisers the demo
   never uses: `prims` lines).

How the data gets there: **a machine snapshot instead of loaders on the printer.** Shown in the
emulator (Dec 2026, `tools/emu/run.py --snapshot-at 900 FILE`, then `--restore FILE`): the
registers, RAM and CCM saved when a race frame begins and restored in a fresh emulator give the
same 25 following screenshots byte for byte and the same race. On the printer, with the same
binary:
- the builder (the emulator) runs the game with the printer's memory map: SRAM and CCM at their
  real addresses and sizes for what the race writes, the flash data region (after the image's
  code) mapped as RAM for what it never writes, and an emulator-only region for what loading
  frees again; the allocator places each block by a profile (an earlier builder run with write
  tracking: Unicorn's `mem_protect` and `UC_HOOK_MEM_WRITE_PROT` do what `mprotect` does on the
  PC) plus the kinds that move (pedestrians, skid marks, gibs, non-car objects, cars);
- at the first race frame it saves the registers and the RAM image; the `.bbf` carries the code
  (only the functions a race runs, with a margin; the rest in the emulator-only region), the
  flash data and the RAM image;
- the printer boots, sets up the board (its state in sections of its own, outside the image),
  copies the RAM image, loads the registers and resumes inside the frame function: the game
  goes on with the printer's platform functions (`gHarness_platform` pointers set again, the
  C library's file and console calls routed to the board instead of semihosting, the game
  clock continued from the saved time). A new race is the image copied again.
Shown in the emulator with the split too (Dec 2026): a PC profile (`--write-track
--alloc-log`, `tools/emu/make_profile.py`: 565 blocks RAM, 8 766 flash, 3 206 freed while
loading) places the M4 build's blocks (`--alloc-profile`; the PC test and the M4 build allocate
in the same order: 12 537 allocations, the same classes) into the printer's RAM, a flash data
arena (4.2 MB with the full-size textures) and an emulator-only arena; restored from a snapshot
with the flash arena read-only and the emulator-only arena unmapped (`run.py --restore
--protect`), the same race runs to its end with no write to flash and no access to the
emulator-only arena, 135 screenshots byte for byte. With another driving
(`lomem_crash.txt`, the same profile) 4 pages are written: the car shadow's material and its
states (`ProcessShadow`: the shadow follows the ground) and a knocked-over object taken out of
its parent's list (`BrActorRemove` writes the neighbouring static actors' links). With the rules
by kind (`port/host_probe.c` `carma_snapshot_rules()` at the freeze: "ram" lines for the blocks
of pedestrians, skid marks, gibs, non-car objects and their list neighbours, the shadow, the
cars' actors) and the solid shadow (`CARMA_SOLID_SHADOW`: the translucent one switches any road
material to lit and back while it draws, so every road material would be RAM) both drives run
with no write to flash; the RAM set is then 588 KB (192 KB of it the PC's screen buffers), the
flash set 3.9 MB, in the full-detail low memory mode (before the cuts and half textures).
The snapshot point moved to the race start (`carma_race_starting()`, `structur.c` right before
`DoRace()`; PC test `--freeze-at-start`, emulator `--snapshot-at-start`): there the PC test and
the M4 build have made the same allocations (after the first drawn frames they part: the scratch
buffer grows differently), and a profile taken later had put a block the M4 still used into the
emulator-only arena. With the cuts (`CARMA_SKIDS=24 PED_DIVISOR=4 MAX_OPPONENTS=2 SCRATCH_FLUSH=1
SOLID_SHADOW=1`, half textures) and the non-car objects still in the track as a rule too
(identifiers "&NN": `DoPullActorFromWorld` rewrites the identifier and moves the actor), both
drives restore with no write to flash; the RAM set is then 557 KB, 257 KB of it the PC's screen
buffers: **~300 KB of game heap, 140 KB of it the track's ~500 non-car actors with their
neighbours and names**, the flash set 2.9 MB. With `CARMA_STATIC_NON_CARS=1` (the objects stay solid like the track:
no knocking down lamp posts) the rule is not needed: **RAM set 184 KB of game heap** (pedestrians
41 KB, actors of pedestrians, skid marks, gibs and cars 38 KB, their prepared models 32 KB,
BRender's renderer with its state stack 22 KB, 2 opponents 14 KB, ...; the non-car array then
stays in flash), flash set 3.0 MB, both drives clean (since: ~165 KB, the RAM models' prepared
arrays aligned to a pointer, stored primitive states shorter, 4 oil spills and a 6-deep state
stack with 4 lights, against the shrapnel and oil spill rules). A printer sum: ~165 KB heap +
~50 KB written statics + 3D buffers (192x120: 69 KB; 160x100: 48 KB) + 16 KB stack =
~280-300 KB against 255.75 KB; next (the state stack done): one
pedestrian in 8 (-20 KB), 16 skid marks, a compact pedestrian state, the 3D window, the back
screen (64 KB, open). Better than static non-cars, later: a hit copies the actor into a small
RAM pool and hides the flash one through a RAM table (`DoPullActorFromWorld`, BRender's actor
walk, the track's column lists).
Static variables split the same way (Dec 2026): `make host-pages` with `--write-statics
--freeze-at-start` over two drives (`write_report.py --statics-list`, the variables neither
wrote), `tools/emu/flashdata.py` (those of 32 B and more: small scalars are set by events a run
may not have, a kill sets three of them) generates `flashdata.ld` for the emulator's linker
script (`make emu EMU_STATICS_RO=list`: a `.flashdata` section in the flash data region): 178
variables, 152.5 KB, leave RAM (the emulated build's `.data` + `.bss` 221 -> 68.5 KB, the PC
test's own tables included); restored with that region read-only too, both drives run with no
write to it. The snapshot's RAM image is then the written statics, the written heap and the
stack.
The code split the same way (Dec 2026): `make host-cov` with `--freeze-at-start` over two drives
(`code_report.py --list`), `tools/emu/racecode.py` (those functions with GCC's clones, the
functions on the stack at the snapshot point, every library and the platform layer `port/`)
generates `racecode.ld` (`make emu EMU_RACE_CODE=list`): the image's `.text` keeps 432.5 KB,
434 KB of code (loaders, menus, network play, ...) moves to `.loadertext`, which `run.py
--protect` makes inaccessible after a restore: both drives run with no access to it.
**So the printer image of the cut configuration would hold**: code 432.5 KB + constants 228 KB
(the loaders' strings still in them) + never-written statics 152.5 KB + the flash data arena
3.17 MB (2.15 MB since the stored states' cache moved to RAM, big models lost their edge
indices, flash blocks their header, normals went to bytes, the track's models were compacted,
the PC's menu screen left the image, stored primitive states lost their output part and cache,
BRender's registry, list entries and most names left the image, and so did the loading screen
and the map view's picture, and the track's UVs and positions went to 16 bits), against
1919 KB: the flash data
must come down to ~1.1 MB (compact prepared models,
smaller textures, BRender's per-material objects shared, no 16-byte header on flash blocks);
RAM: ~68 KB of written statics (the PC test's own tables included) + ~170 KB of written heap +
3D buffers + stack.
First flash cut, done (Dec 2026): BRender's stored renderer state (softrend `sstate.h`) was
652 B, 520 B of it `cache`, never saved into a state in flash. Under `PRUSA_CARMA` the cache
lives in a RAM table of `CARMA_STORED_CACHES` entries (`port/carma_tune.h`, default 16, ~528 B
each; `sstate.c`): the flash data arena 3.18 -> 3.01 MB (`make snapshot-check`, 0 misses),
`.bss` +8.4 KB, a race frame +0.5 % instructions (states out of the table work out their cache
again). Second, done: models of more than 4 faces are prepared without edge indices (6 B a
face, `prepmesh.c` `PrepareGroups`; edges only serve drawing faces as lines, which the game does
with its one-face line model): flash data 3.01 -> 2.94 MB, the PC race heap 8.47 -> 8.17 MB
(both cuts). Third, done: blocks of the flash data arena have no allocator header
(`mem_track.c`: freeing one is a no-op, told by its address): 2.94 -> 2.83 MB. Fourth, done:
prepared vertex normals packed into bytes (`formats.h` `carma_normal8`, 4 B instead of 12 a
vertex; `prepmesh.c` packs, softrend's vertex loops unpack; `-DCARMA_FLOAT_NORMALS` keeps the
floats): 2.83 -> 2.67 MB; the smooth-lit render-test scenes change by one shade step in
0.08-0.26 % of their pixels (golden.txt updated), the games stay the same. Fifth, done: the
track's prepared models compacted once Dethrace has freed their originals (`world.c`
`DodgyModelUpdate` -> `prepmesh.c` `BrModelCompactPrepared`: a new block without the user words,
which only map prepared vertices and faces back to originals that are gone, and with all-zero
colours pointing at shared const zeros; every colour of the race's models is zero), and
prepared arrays aligned to a pointer instead of BRender's 32-byte Pentium cache line: 2.67 ->
2.49 MB (prepared models 1 026 -> 848 KB, +4 KB of zeros in `.rodata`), same pictures, same races.
Sixth, done: the PC's screens out of the image. The rules mark the menus' low resolution screen
(`gTemp_screen`) and the virtual frame buffer's front pixels "temp" (`port/host_probe.c`,
`carma_mark_temp`; `make_profile.py` puts them in the emulator-only arena unless the race writes
them); the front pixels were only ever filled black by `ClearEntireScreen` at the race start
and never shown (the harness presents the back screen), so under `PRUSA_CARMA` that fill is
gone (`graphics.c`): flash data 2.49 -> 2.43 MB, and the RAM set loses the front screen (64 KB:
the PC's screens in it are now the back screen and depth buffer, 193 KB, which the printer has
its own of). Seventh, done: stored primitive states (pentprim, one per material) end before
their output part and cache (`pstate.c` `CarmaPrimitiveStateNewStored`, created by softrend's
`StateCopyToStored`: 196 of 396 bytes; stored states hold no output part, and one in flash could
not keep a cache), the match each one last had kept in a RAM table of `CARMA_PSTATE_MATCHES`
entries instead (`port/carma_tune.h`, 64 x 20 B; restored, only the ranges are worked out
again): 2.43 -> 2.36 MB, the RAM set -1.8 KB, a race frame +0.7 % instructions (without the
table +2.5 %: every material switch matched again); the boot race's 60 screenshots byte for
byte as before. Eighth, done: classes a race does not use out of the image
(`tools/emu/snapshot_check.sh` `TEMP_CLASSES`, `make_profile.py --temp`): BRender's registry
(the game looks names up while loading, and in a race only for its detail keys, which the
printer will not have), object containers' list entries (walked when an object is made or
freed, which a race does not) and the strings but for the identifiers of materials and actors,
which a race reads (`port/host_probe.c` "keep" rules, `carma_mark_keep`: car.c takes a wheel's
surface from the material name, raycast.c and finteray.c skip "!" materials and "&" objects);
a try with every string out missed exactly those. The PC test's models probe skips its registry
walk in the emulated build. 2.36 -> 2.29 MB (registry and list entries) -> 2.27 MB (names).
Ninth, done: two full-screen pictures a race on the printer does not show, by rule ("temp"):
the loading screen (`LOADSCRN.PIX`, still held as the splash: `KillSplashScreen` frees it after
the race) and the track map of the map view (`gCurrent_race.map_image`, `CITBMAP3.PIX`; the map
view is a key, `gMap_mode`, which the printer will not have): 2.27 -> 2.15 MB. What else is in
the 870 KB of pixels (`-DCARMA_PIX_STATS`: a "pix" line per registered pixelmap with its
allocation number, DETAILS.md): textures of the track, cars and pedestrians (cops' sprites 88
KB, flames 54 KB), shade, fog and blend tables 92 KB + 16 KB, the headup messages, fonts.
Tenth, done: the UVs of a compacted model's groups in 16 bits where they fit (`formats.h`
`carma_map16`, `CARMA_GROUPF_MAP16` in the group's `carma_flags`, which sits in what was
padding: whole repeats as an offset, a step of 1/512 of a repeat, exact in float; groups
spanning 128 repeats or more keep their floats): softrend's vertex loops unpack (`rend.h`
`CARMA_VM`), Dethrace's collision through `carma_group_map()` (the hit point's UV in
`finteray.c`, `raycast.c`; the face list keeps its face's group and vertex numbers instead of
three UV pointers, the same 12 bytes, read by the shadow in `graphics.c`): 2.15 -> 2.08 MB;
the races the same, their screenshots 0.2-2 % of the pixels apart (texel edges on the road).
Eleventh, done: the positions of a compacted model's groups in 16 bits (`formats.h`
`carma_pos16`, `CARMA_GROUPF_POS16`): one grid of 1/512 of a unit for every group (integer
offsets per group), so a vertex two groups or models share lands on the same point and no
cracks open; every track group spans under 128 units and fits; the model's bounds grow by two
steps (a model fully on screen is drawn without clipping). softrend unpacks once per vertex
(`rend.h` `CARMA_VP`), Dethrace's collision through `carma_group_pos()` (`finteray.c` once per
face, `raycast.c`): 2.08 -> 1.98 MB (prepared models 787 -> 693 KB). Collision now meets the
gridded track, so the scripted drives go elsewhere after a few hundred frames (`boot`: 2 kills
instead of 7, the car held at a wall longer; a build with the grown bounds alone plays the old
race exactly): the game looks and plays as before in the screenshots. The PC and M4 drives of
`lomem_crash` parted too, and `make snapshot-check` caught a write the profile had not seen:
debris (`gShrapnel`, spark.c) hung under `gNon_track_actor` in a crash. New rules (by kind,
`port/host_probe.c`): the 15 shrapnel actors, the 15 oil spills with their models and materials
(oil.c updates both when a wrecked car spills) and `gNon_track_actor` with its children: the RAM
set +15 KB, won back by `CARMA_OIL_SPILLS` (`port/carma_tune.h`, upstream 15; the cut
configuration keeps 4: -12 KB). And softrend's state stack and light slots as switches
(`CARMA_STATE_STACK`, `CARMA_STATE_LIGHTS`, default 8 each; a race reaches 5 levels and 1
light): the cut configuration's 6 and 4 take the renderer from 9 x 1 864 B to 7 x 1 448 B
(-7 KB). The game heap in RAM at the race start is now 165 KB (172 142 - 7 056 B; without the
PC's back screen and depth buffer).

The flash budget as it stands (cut configuration, `make snapshot-check`; the payload by class
from `build/snapcheck/alloc.profile` and the PC run's "alloc" lines) and what each step could win:

| In flash | now | step | after (estimate) |
|---|---|---|---|
| prepared models (117 blocks) | 1 182 KB (693 KB since normals in bytes, the track compacted and its UVs and positions in 16 bits) | a compact plane equation (16 B a face: softrend culling and lighting, Dethrace collision) | ~650 KB |
| pixels (343 blocks) | 934 KB (742 KB since the menus' screen, the loading screen and the map view's picture left) | textures at a quarter (-138 KB, blurred buildings, striped roads: Kerny's call) | ~600 KB |
| BRender objects: primitive states, stored states, list entries | 252 KB (155 KB since stored primitive states end before `out` and list entries left) | | ~155 KB |
| actors, materials, strings, pixelmap headers, registry, pedestrian data | ~330 KB (~260 KB since the registry and most names left) | | ~260 KB |
| code + constants in the image | 434 + 232 KB (409 + 229 KB since the game's code is at `-Os`; 363 + 229 KB since the C library's unreachable code left) | constants of loader-only code with it; a small `printf` (~15 KB) | ~550 KB |
| static variables in flash | 152 KB | | 152 KB |

Now (Dec 2026, after the ninth cut) the image would be 2 964 KB (flash data 2 145, code 434,
constants 232, statics 153) against 1 965 KB (1919 KiB); after every step in the table ~2.4 MB:
~0.5 MB has to come from somewhere bigger (fewer pedestrian kinds or car models, a lower-detail
track, smaller headup pictures) or from the external flash (needs Kerny's go, as prusa_quake's
`-xflash`; data used per frame must then be copied into RAM, which is the scarcer of the two;
candidates read rarely: the headup messages, flames and explosions, the cops' sprites). Next: the prepared models' vertex format (UVs and
positions in 16 bits, a compact plane equation: ~0.15-0.2 MB of the 848 KB; softrend's transform
and lighting and Dethrace's collision code read them; measured ranges in DETAILS.md, Prepared
models).
Risks: a write into a "never written" block the profile and the rules missed is a fault on the
printer (more and varied profile runs, the PC test's `--write-enforce`); a call into code left
out (the same, a fault handler that names it). Alternatives: a converter writing
BRender structures (much per-format code), or prusa_quake's way (data from the USB stick into
an internal flash cache at race start: loaders and their RAM peak on the printer).

Steps: (1) done: low memory mode measured, write tracking, BRender's per-frame cache
invalidation removed; (2) done on the PC: a profile enforced against another race
(`--write-enforce`, `lomem_crash.txt`): with BRender's cache saves skipped for read-only
stored states it misses 30 blocks (5 KB), all of moving kinds; next the split by kind
(everything pedestrians, skid marks, gibs, non-car objects and cars own goes to RAM: walk the
game's own lists after loading) plus the profile; (3) the RAM cuts above, each measured with
`lomem.txt` (`write` and `mem` lines); (4) data reduction: textures halved (done as a data step:
`make demo-data-half`, the race heap 4.51 -> 3.96 MB, pictures fine), then the compact
prepared model inside BRender (1.41 MB -> ~0.67 MB, DETAILS.md); (5) the snapshot builder: the machine snapshot and the RAM/flash/emulator-only split by profile
work in the emulator, with the rules by kind, the statics split and the code split (all
checked by restoring two drives with everything read-only or inaccessible that the printer
will not have writable); next the flash data budget (above), the printer's real memory map
(SRAM 192 KB and CCM 64 KB) and the printer's restore (phase D). The snapshot point: `DoGame` (`structur.c`) right before
`DoRace()`, after `InitRace`, the grid and `InitialiseCarsEtc`: the printer then calls
`DoRace()` itself, and a new race is the snapshot restored again.

**D0. The game on an emulated M4: done (Dec 2026).** `make emu` builds the whole game with the
PC test's platform layer for the Cortex-M4F (newlib, ARM semihosting); `tools/emu/run.py`
runs it in Unicorn (`make DATA=build/data/carmdemo EMU_PYTHON=<venv>/bin/python emu-test`,
`EMU_COUNT=1001-1010` counts instructions per frame and per function). A race frame costs ~9 M
instructions (~70 ms at 168 MHz by the render test's model), 6.2 M with affine walls and no fog
(DETAILS.md, Speed of the game). This is also the snapshot builder's base: the same build
with the printer's memory map and an allocator placing blocks in RAM or flash (phase C).

**D. Printer.** Board code: done for the demo (`platform/xbuddy/`, `port/xb_demo.c`).
For the game: `port/xb_main.c` with the game; the game's 8-bit back buffer pushed like
`push_frame()` (320x200 centred: 37 ms); data appended to the image like prusa_duke3d
(`tools/attach_data.py`, the user builds the `.bbf` from their own data) or from the USB stick
into a flash cache like prusa_quake (Releases could then carry the firmware alone). Dethrace's
`DETHRACE/common/input.h` hides `platform/xbuddy/input.h` on the include path (the demo builds
without Dethrace's paths): rename or include by path. SAFETY.md gets the game's claims first.

**E. Speed.** The game's own frame (D0, DETAILS.md): the perspective rasteriser is half of it;
the game's option `WallTexturingLevel 1` (affine walls) saves 25 %, `DepthCueingOn 0` 7 % more;
the software doubles left (~8 %) sit in game code: `sqrt`/`sin`/`cos` on doubles, collision
ray picks, `CalcForce` (Dethrace edits with float literals and `sqrtf`, measured with
`--callers`). Done: the x87 emulation in float (0.0.3); x86 registers and flags as locals
(0.0.4); plain C span loops (flat, Gouraud, 2^n, AWTM) and the triangle setup in float C
(0.0.5); the perspective scanlines in plain C (0.0.7). DETAILS.md, Speed has the numbers.
Measure every step with `make m4-count` (and `M4COUNT_BLOCKS=20` for the hottest code blocks;
`arm-none-eabi-objdump -d --start-address=` shows them), keep `make render-test` / `m4-render-test` CRCs, and compare a C rewrite against
the original over many frames: build `render_test` twice (`make HOST=build/host-o2
RENDER=build/render-o2 SAN= CARMA_DEFS=-O2 build/render-o2/render_test`, and the same into
other folders with `-DCARMA_X86_SPANS -DCARMA_X87_SETUP` added), run each as `render_test - 256`
and compare the `frame` lines. Next, in order of what the game's "prim" lines will show (the
BRender fork ported only the 81 rasterisers the game uses, the other 138 are `BrAbort()`
stubs; `PRUSA_CARMA_PRIM_STATS`):
- perspective: plain C since 0.0.7 (`persp_span`); the texture size is still a run-time value
  in it (constants per size would cost ~36 KB of flash). The game's perspective materials
  could also stay affine on the printer: walls go linear with `gWall_texturing_level =
  eWTL_linear` (`world.c`), the road keeps the flag (`FaceIsRoad`), horizon/oil/splash set it;
- the perspective path's own `SETUP_FLOAT` (`pfpsetup.c`, a variant of the one rewritten in
  0.0.5: it also fills `top_mid_bot_vertices` and `work.tsl.direction`), and
  `SETUP_FLOAT_UV_PERSPECTIVE`;
- `SETUP_FLOAT_PARAM` (C since 0.0.3, ~100 instructions per call, 3-4 calls per triangle);
- the remaining doubles: `BrMatrix34Inverse`, `BR_SQRT`/`sin`/`cos` through newlib's double
  functions; the game's own (DETAILS.md, Double precision, once it runs);
- hot data in CCM (the span loops' `work`/`workspace` structs are in SRAM: no wait states
  either way, but CCM keeps the DMA of the display push off the CPU's bus).

**F. Controls and polish.** Knob = steering, the touchscreen's left part = throttle/brake (Kerny; MEETINGS.md),
USB keyboard and gamepad (`platform/xbuddy/usb.c` boot-protocol keyboard and mouse now;
ZX_Spectrum_Emulator's gamepad parser later). Beeper for engine/crash sounds.

## Where things are

| What | Where |
|---|---|
| Our engine edits | `grep -rn PRUSA_CARMA engine` |
| Allocation hook | `engine/dethrace/DETHRACE/common/drmem.c` `DRStdlibAllocate`, `engine/brender/core/std/stdmem.c` |
| Screens and depth buffer | `engine/dethrace/DETHRACE/pc-all/allsys.c` `PDAllocateScreenAndBack`, `common/graphics.c`, `common/init.c` |
| Track loading / rendering | `common/world.c` `LoadTrack`, `common/brucetrk.c` |
| Cars, crush | `common/car.c`, `common/crush.c`, `common/loading.c` `LoadCar` |
| Main loop | `common/mainloop.c`, `common/structur.c` `DoProgram` |
| Rasteriser selection, statistics | `engine/brender/drivers/pentprim/match.c` |
| Span loops (plain C: `CARMA_C_SPANS`; locals: `X86_LOCAL_REGS`) | `pentprim/zb8.c`, `zb8p2*.c`, `fti8_piz.c`, `zb8awtm.c`, `fti8pizp.c`; helpers `pentprim/common.h`; `x86emu/include/x86emu.h` |
| Triangle setup (float C: `CARMA_C_SETUP`) | `pentprim/fpsetup.c` `SETUP_FLOAT`, `SETUP_FLOAT_PARAM`; `pfpsetup.c` (perspective, emulated) |
| Instruction counts (M4) | `tools/render_test/m4_count.py`, `make m4-count` |
| Renderer state size | `engine/brender/drivers/softrend/state.h` (`MAX_STATE_STACK`, `MAX_STATE_LIGHTS`) |
| Demo firmware | `port/xb_demo.c` (printer), `port/demo_scene.c` (scene), `platform/xbuddy/xbuddy.ld` |
| Low memory mode | `grep -n gAusterity_mode engine/dethrace/DETHRACE/common/*.c`; `-lomem` sets `gAustere_override` (`pc-all/allsys.c`) |
| Write tracking, game probe | `port/mem_track.c` (`CARMA_WRITE_TRACK`), `tools/host_test/write_report.py`; `port/host_probe.c` |
| BRender caches written per draw | `drivers/softrend/v1model.c` (`RendererStateSave` after each group), `sstate.c` `StateCopyToStored`, `pentprim/pstate.c` `partSet` |

## Environment (cloud session)

```bash
apt-get install gcc-multilib gcc-arm-none-eabi libnewlib-arm-none-eabi \
    gcc-arm-linux-gnueabihf libc6-dev-armhf-cross qemu-user
```

Ubuntu 24.04: arm-none-eabi-gcc 13.2.1 (the other games used 16.2.0; nothing here depends on
it), qemu-arm 8.2 (no TCG plugins in Ubuntu's build: `make m4-count` counts instructions from
its `-d in_asm,exec,nochain` log instead, streamed, never stored: it is gigabytes). valgrind
(callgrind) works on the 32-bit PC builds for profiles; memcheck would need `libc6-dbg:i386`. On Ubuntu
`gcc-multilib` and `gcc-arm-linux-gnueabihf` conflict: installing the second removes the first
and its `/usr/include/asm` link; the Makefile then adds `-idirafter /usr/include/x86_64-linux-gnu`
to the 32-bit flags (gcc-13-multilib and libc6-dev-i386 stay). Pillow for the
contact sheets is preinstalled. Don't put `rm` in a shell command the session's safety check
can't parse (it blocked heredocs that only contained the Makefile's `clean` text): edit
files with the editor tool instead.

## Open questions

- Licence: Dethrace's LICENSE is GPL v3, its README adds "non-commercial use only" and "only
  with assets from an owned copy of Carmageddon". Nothing is sold. Game data in the repository
  and in Releases: Kerny decides before the final release (Decisions).
- The 3D window size: decide in phase E with the demo's numbers.
