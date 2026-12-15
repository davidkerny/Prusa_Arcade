# Changelog

## 0.0.3 (Dec 2026): BRender's rasteriser setup without software doubles

- BRender x86emu (`#ifdef PRUSA_CARMA`): the emulated x87 stack in `float` instead of `long
  double` (software double on the M4F). The x87 "add 1.5 * 2^e, store as double" conversion to
  fixed point is a tag on the register, `FSTP64` builds the exact double with integers; tagged
  plus or minus plain stays tagged. `SETUP_FLOAT_PARAM` in plain float C. Double helper calls
  in the render test on the M4 code: 36 000-75 000 -> ~860 per frame (about 10-21 ms -> 0.2 ms
  at 168 MHz); pictures within 3 (PC) / 15 (M4) pixels of upstream's. `-DCARMA_X87_DOUBLE`
  (`make CARMA_DEFS=...`) builds upstream's version.
- Render demo in two variants: `-renderdemo` (float) and `-renderdemo-x87double` (upstream), to
  measure the difference on a printer; the screen names the variant.
- `make m4-render-test`: the render test built exactly as the firmware (arm-none-eabi, M4F,
  newlib-nano) under qemu-arm (`tools/render_test/m4_linux.c`: Linux system calls), every
  `__aeabi_d*` call counted and its callers named (`callers.py`), shots compared with the PC's.
- Host builds: `-msse2 -mfpmath=sse` (single-precision float as on the M4F; `golden.txt` new).
- Makefile: header dependencies for the firmware, qemu and M4 objects too (a stale object after
  `x86emu.h` changed gave wrong measurements).

## 0.0.2 (Dec 2026): render demo firmware, BRender fitted for the MCU

- Render demo firmware (`make bbf` -> `prusa_carma-<printer>-0.0.2-renderdemo.bbf`, xBuddy and
  XLBuddy, reproducible): BRender draws 7 synthetic scenes at 256x128 with the frame times on
  screen; knob changes the scene, held 10 s restarts into the bootloader; USB keyboard arrows.
  Board code from prusa_duke3d (`platform/xbuddy/`, unchanged but `xbuddy.ld`), TinyUSB, CMSIS;
  SAFETY.md claims and greps for it.
- BRender (`#ifdef PRUSA_CARMA`): renderer state stack 32 -> 8 and lights 48 -> 8 per state
  (the renderer object 199 KB -> 17 KB; peaks printed by the PC test); no dense token -> entry
  maps (11.8 KB of heap; entries searched with the same result).
- Tests without game data: `make render-test` (synthetic scenes, CRC per frame against
  `tools/render_test/golden.txt`), `make qemu-render-test` (the same as 32-bit ARM code under
  qemu-arm), `make demo-test` (the demo scene with the printer's heap), `make platform-test`
  (board logic, from prusa_duke3d) in `make unit-test`.
- Rasteriser statistics (`PRUSA_CARMA_PRIM_STATS`, PC builds): which pentprim rasterisers a
  run draws with.
- `port/mem_track.c`: per-class tables only on the PC (`CARMA_MEM_CLASSES`).
- Dethrace `gMain_flic_list` (372 FLIC descriptors) const; the loaded files' data pointers and
  sizes in `gMain_flic_data[]` / `gMain_flic_size[]` (-10.4 KB). ARM probe: static RAM 179 KB.
- Makefile: 32-bit host builds without `gcc-multilib` (conflicts with the ARM Linux cross
  compiler on Ubuntu).

## 0.0.1 (Dec 2026): PC test, ARM size probe, static RAM 296 -> 198 KB

- Imported Dethrace `776c14c` and the BRender 1.3.2 fork `d874c6f` (subset, unmodified first
  commit; `engine/UPSTREAM.md`).
- Own Makefile. `make host`: the game on a PC without a window (32-bit, ASan/UBSan), virtual
  time, scripted keys, PPM shots, heap accounting per memory class; no network, no Smacker.
- `make arm-probe`: the engine for Cortex-M4F with board stubs, size report.
- Engine edits (`#ifdef PRUSA_CARMA`):
  - allocators (`drmem.c`, BRender `stdmem.c`, replay buffer, TRNSLATE buffer) through
    `carma_alloc()`; our headless platform registered in `harness.c`;
  - BRender pentprim: primitive tables `const`; `renderBegin` hands out one RAM copy of the
    matched block (upstream wrote the subdivide flag into the table) (-41 KB);
  - Dethrace font width tables as bytes, with a range check while loading (-14 KB);
  - harness config: small fixed buffers, one game directory (-12.6 KB);
  - BRender predefined tokens `const`, walked after the run-time tokens in upstream's order
    (-13 KB; `make unit-test` compares the token dump with upstream's `token.c`);
  - `gEdit_funcs` (edit-mode key table) `const` (-5.6 KB);
  - BRender datafile stack 1024 -> 64 entries, peak counted (-11.5 KB).
- `make unit-test`: script parser, token table.
