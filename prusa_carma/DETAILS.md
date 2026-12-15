# Details: hardware, memory, measurements

State 0.0.1: the engine builds for the PC (headless test) and for Cortex-M4F (`make arm-probe`,
not runnable: board code missing). No run with game data yet (see HANDOFF.md, "Game data").

## Hardware against the game

| | Carmageddon (1997, DOS) | xBuddy / XLBuddy |
|---|---|---|
| CPU | Pentium 75-90 (from memory, not checked) | STM32F427, Cortex-M4F 168 MHz, single-precision FPU only |
| RAM | 16 MB (from memory, not checked) | 191.75 KB SRAM (DMA) + 64 KB CCM (CPU only), no external RAM |
| Code + data | CD + hard disk | 1919 KB internal flash behind the Prusa bootloader (the 8 MB external flash belongs to the official firmware) |
| Display | VGA 320x200 8-bit (or 640x480) | ILI9488 480x320 on SPI6 at 42 MHz, RGB666 = 3 bytes a pixel: 5.25 MB/s |
| Sound | Sound Blaster | beeper |

Display time per frame (push only, the drawing comes on top): 320x200 = 192 000 B = 37 ms
(at most 27 fps); 480x300 (x1.5) = 82 ms (12 fps); a 320x152 3D window = 28 ms.

## Engine

- Dethrace `776c14c` (2026-12-14): Carmageddon rebuilt in C from the original's debug
  symbols, function by function; SDL2 harness upstream, here our own platform.
- BRender 1.3.2 fork `d874c6f` (dethrace-labs): the original x86 8-bit software renderer
  transliterated into C. `drivers/softrend` = geometry (transform, clip, lighting),
  `drivers/pentprim` = rasterisers (z-buffered, textured, 8-bit, shade tables),
  `drivers/virtual_fb` = the frame buffer in memory. `pentprim`'s triangle setup runs the
  original x87 code on an emulated FPU stack of `long double` (`x86emu/include/x86emu.h`):
  software doubles on the M4F.
- Rendering path in the game: `BrZbSceneRenderBegin/Add/End` (z-buffer) into `gRender_screen`
  with `gDepth_buffer` (16-bit); the track is added per visible column (`brucetrk.c`); the
  rear-view mirror is a second render into its own pixelmap and depth buffer
  (`graphics.c`); pratcam and the 2D overlays render with a 2D camera.
- Screens allocated by `PDAllocateScreenAndBack()` (`pc-all/allsys.c`): the virtual frame
  buffer, a back screen (matching) and `gTemp_screen`, each 320x200 8-bit = 64 000 B, plus the
  depth buffer 320x200x2 = 128 000 B: 320 KB before anything else at 320x200.
- Memory: every allocation goes through `DRStdlibAllocate(size, type)` (`common/drmem.c`);
  BRender uses it too once `InstallDRMemCalls()` ran. `type` = BR_MEMORY_* (1-45) or the
  game's kMem_* (129-245), names in `gMem_names[]`. The PC test counts per type.
- The action replay buffer is 15 MB minus 300 KB (`PDAllocateActionReplayBuffer`); every
  prusa_carma build passes `-noreplay`.

## Static RAM (ARM probe, `make arm-probe`)

`arm-none-eabi-gcc` 13.2.1 (Ubuntu 24.04 package), `-Os`, `-ffunction-sections
-fdata-sections`, `--gc-sections`, newlib-nano. Static = `.data` + `.bss`; heap, frame
buffers, depth buffer and stack come on top. Limit: 255.75 KB (SRAM minus the bootloader's
256 B DXRAM, plus CCM).

| Step | Flash | Static RAM |
|---|---|---|
| import, unmodified (only our allocator hooks) | 906 KB | 296 KB (116 %) |
| pentprim primitive tables const (one RAM copy of the matched block) | 906 KB | 255 KB |
| font widths as bytes, harness config buffers small | 906 KB | 228 KB |
| BRender predefined tokens const, edit-mode table const | 906 KB | 210 KB |
| BRender datafile stack 1024 -> 64 entries | 906 KB | 198 KB (78 %) |

By part (0.0.1):

| Part | Flash | `.data` | `.bss` | RAM |
|---|---|---|---|---|
| Dethrace game | 513 383 | 50 992 | 107 183 | 158 175 |
| BRender core | 223 848 | 15 387 | 6 368 | 21 755 |
| BRender softrend (geometry) | 67 416 | 396 | 7 340 | 7 736 |
| port (heap statistics, host-sized) | 1 216 | 32 | 5 176 | 5 208 |
| Dethrace harness | 9 993 | 4 100 | 548 | 4 648 |
| BRender pentprim (rasteriser) | 116 819 | 1 400 | 1 280 | 2 680 |
| BRender virtual_fb | 2 554 | 1 040 | 0 | 1 040 |
| libc/libgcc | 67 175 | 556 | 368 | 924 |
| Dethrace S3 (sound) | 9 170 | 0 | 616 | 616 |

Biggest left (0.0.1): `gProgram_state` 13 528 (whole game state, includes the player's
`tCar_spec`), `gMain_flic_list` 13 392 (FLIC descriptors: constant names and positions plus
run-time data pointers, initialised), `gFace_list__car` 10 800 (collision face list),
`gFonts` 5 292, BRender `scache` 5 136, `gHeadups` 4 980, `gRace_list` 4 800,
`gGuarantee_list` 4 800, `gCurrent_race` 4 468, `gAdditional_models` 4 000,
`gGroove_funk_bindings` 3 840, `gWreck_array` 3 720, `gSmoke_column` 3 100, `gSkids` 2 800.

Not linked: BRender `core/pixelmap/quantize.c` (1 MB of colour quantiser tables, a tool),
`core/fmt/*` (3DS/ASC/BMP/GIF/IFF/NFF/TGA/VUE loaders: the game loads only BRender datafiles),
the OpenGL, 3dfx, DirectDraw and VESA drivers, Smacker, miniaudio, sockets.

## Double precision

Hardware floating point on the M4F is single precision only; `double` arithmetic is
software (`__aeabi_dmul` & co., tens of cycles each). The ARM probe pulls in double
arithmetic from nearly every game file (literals without `f`, `sqrt`/`sin`/`cos`/`fabs` of
floats through the double functions, explicit doubles) and from pentprim's triangle setup
(x87 emulation in `long double`). `-fsingle-precision-constant` removes only part of it
(tested: still ~60 objects call double helpers). Candidates: `-include tgmath.h`-style float
math, `float` in `x86emu.h`'s FPU stack, plain-C float rasterisers (HANDOFF.md, phase E).

## Tests

| Test | What |
|---|---|
| `make unit-test` | `port/script.c` parser (good and bad scripts); BRender token table with prusa_carma's const predefined tokens: the dump (561 lines: count, every token in walk order, lookups, new tokens) must equal upstream's `token.c`'s |
| `make DATA=... host-test` | the game on the PC (ASan, UBSan), `tools/host_test/*.txt`: shots, "mem" lines, the datafile stack's peak; not run yet (no data) |
| `make arm-probe` | size report above, `build/arm/report.txt` |
