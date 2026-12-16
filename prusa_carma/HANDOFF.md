# HANDOFF: prusa_carma

Version 0.0.7 (`VERSION`), Dec 2026. **No game on the printer yet.** Goal: Carmageddon (Dethrace
engine, BRender software renderer) as a standalone firmware for the xBuddy printers like the
other games here. What exists: the game on a PC test (it runs the freeware demo: menus, a
race), size, RAM and speed work on the engine, and a **render demo firmware** (BRender on the
printer, synthetic scenes, frame times on screen).
Read AGENTS.md (rules, layout), DETAILS.md (numbers), SAFETY.md (claims) too.

## Status in short (0.0.7, 16 Dec 2026)

| | |
|---|---|
| Game on the PC | **runs the freeware demo** (`data/carmdemo.zip`): menus, a race, driving, no sanitizer error; heap 2.5 MB in the menus, **8.5 MB in a race** (DETAILS.md, The game with the demo data) |
| Game on the printer | no: RAM not fitted (the race's 8.5 MB against ~0.1 MB) |
| Render demo firmware | builds (`make bbf`: 4 printers x 2 variants, reproducible; no XL for now, `make bbf-xl`); **not run on a printer yet** |
| Renderer speed, M4 build (`make m4-count`, rough estimate at 168 MHz; 320x200, ~285 small triangles) | flat 6.6 ms, Gouraud 7.1, 2^n textures 9.2-11.4, odd-sized (AWTM) 18-20, perspective 29-31 ms per frame; 0.0.3: 19-60 ms |
| Whole game on the ARM probe | static RAM 136 KB of 255.75 KB (296 KB at the import), flash 922 KB of 1919 KB |
| Tests | `render-test`, `qemu-render-test`, `m4-render-test` (80 frames, the three builds bit-identical), `unit-test`, `demo-test`, `arm-probe`, `bbf`: all pass |
| Waiting for Kerny | the demo's numbers from a printer (Next steps 1) |

## Decisions (Kerny)

- **Pedestrians stay, and running them over must show blood** (Dec 2026). The game's gore mode
  stays on: `gProgram_state.sausage_eater_mode` 0 (the harness's `gore_check` stays 0, no
  `-sausage`). Dethrace's "zombie version" would load `BORING.TXT` instead of `PEDESTRN.TXT`,
  the "geb" instead of the "gib" pixelmaps, plain skid materials instead of blood and no
  cursor giblets. Keep: pedestrians (`pedestrn.c`, sprites from the data), their gibs
  (`BurstPedestrian`, `MungePedGibs`, `gPed_gibs[30]`), blood trails from the wheels
  (`BloodyWheels`, `skidmark.c`), blood smudges on the car (`SmudgeCar`, `spark.c`). Fewer
  pedestrians at a time is fine if RAM needs it, none is not. Checked on the PC (Dec 2026):
  the demo runs in the gore mode (`PEDESTRN.TXT`, `BIGGIBS*.PIX`, `GIBSMEAR` read), and
  `tools/host_test/peds.txt` (pedestrians attracted to the cars) shows red blood and gibs
  when they are hit (`build/host/peds-sheet.png`, frames q1020-q1025, q1105, q1245).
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

1. **Flash the render demo on a printer** (Kerny): `prusa_carma-<printer>-0.0.7-renderdemo.bbf`
   and `...-renderdemo-x87double.bbf`, and note per scene: "render" ms, "display" ms, fps,
   stack free (README.md, The render demo). That gives the renderer's real speed, checks the
   `m4-count` estimates (DETAILS.md, Speed: instructions are exact, the milliseconds a model),
   shows the saving of the float x87 and what is left for phase E. If it crashes: the error
   screen shows the log tail; a photo of it.
2. **Phase C with these numbers** (The plan, C): what stays in RAM, what goes to an external
   store, what shrinks. Phase B leftovers: a script for a race end (the demo's timer) and a
   crash. The demo is in git (`data/carmdemo.zip`, added by Kerny: a session cannot fetch it,
   the site's bot protection answers 403).
3. Phase B below.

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

**C. Fit the heap (the hard part).** The numbers (DETAILS.md, The game with the demo data): a
race holds 8.5 MB on the PC, ~6.3 MB of it read-only data (textures 3.3 MB, prepared models
1.85 MB, pratcam 0.63 MB, ...) and ~2.2 MB state (actors, renderer objects, the 543
pedestrians' array 207 KB, strings, crush data, ...); the printer has ~0.1 MB of heap. Static
RAM: 136 KB, 122.8 KB of it `.bss` game state (DETAILS.md, Static RAM). Where it goes:
- Read-only data in flash, read in place: models (vertices, faces), **prepared models**
  (BR_MEMORY_PREPARED_MODEL: ~10 KB for the demo's 105 vertices / 140 faces), pixelmaps
  (textures, shade tables, fonts), materials. A PC converter (`tools/`, like prusa_duke3d's
  pack or next-hack's MCU layout) writes them pre-parsed with flash addresses; the loaders
  (`BrModelLoad`, `BrPixelmapLoad`, `DRPixelmapLoad`, `LoadTrack`) take them from there.
  BRender reads textures in place already (pentprim's stored buffers do not copy pixels).
- Screens: the game allocates the virtual frame buffer device, a back screen and
  `gTemp_screen` (3 x 64 KB at 320x200) plus a 128 KB depth buffer. BRender draws the same
  into plain memory pixelmaps without any output device (render test "nodev"): one 8-bit
  buffer, a smaller 3D window, or horizontal strips with a strip-sized depth buffer. No
  rear-view mirror (Decisions: a second render with its own buffers saved).
- Car crush (`crush.c`, kMem_crush_data, undamaged vertex copies): the player's car only, or
  deltas. Fewer opponents, smoke, sparks (static arrays); pedestrians and blood stay
  (Decisions): at most fewer pedestrians at a time.
- FLIC menus (`flicplay.c`, kMem_flic_data): from flash, no RAM copy; or simpler menus.
- `gProgram_state` 13.5 KB, `gFace_list__car` 10.8 KB (collision faces): check what is big
  and what the race really needs (B's numbers).
- BRender's scratch buffer grows to the biggest model's need and stays (32 KB peak in the
  render test while preparing models): prepared models from flash avoid most of it.

**D. Printer.** Board code: done for the demo (`platform/xbuddy/`, `port/xb_demo.c`).
For the game: `port/xb_main.c` with the game; the game's 8-bit back buffer pushed like
`push_frame()` (320x200 centred: 37 ms); data appended to the image like prusa_duke3d
(`tools/attach_data.py`, the user builds the `.bbf` from their own data) or from the USB stick
into a flash cache like prusa_quake (Releases could then carry the firmware alone). Dethrace's
`DETHRACE/common/input.h` hides `platform/xbuddy/input.h` on the include path (the demo builds
without Dethrace's paths): rename or include by path. SAFETY.md gets the game's claims first.

**E. Speed.** Done: the x87 emulation in float (0.0.3); x86 registers and flags as locals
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

**F. Controls and polish.** Knob = steering, touch zones = throttle/brake (or the knob click),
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
