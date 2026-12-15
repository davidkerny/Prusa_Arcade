# Details: hardware, memory, measurements

State 0.0.4: the engine builds for the PC (headless test) and for Cortex-M4F (`make arm-probe`,
the whole game with board stubs, not runnable); the render demo firmware (BRender only) builds
for the printer. No run with game data yet (HANDOFF.md, Next steps).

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
| 0.0.2: tokenval without maps, mem_track per-class tables PC only | 905 KB | 189 KB (74 %) |
| 0.0.2: `gMain_flic_list` const, its data pointers and sizes in two small arrays | 905 KB | 179 KB (70 %) |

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

Biggest left (0.0.2): `gProgram_state` 13 528 (whole game state, includes the player's
`tCar_spec`), `gFace_list__car` 10 800 (collision face list),
`gFonts` 5 292, BRender `scache` 5 136, `gHeadups` 4 980, `gRace_list` 4 800,
`gGuarantee_list` 4 800, `gCurrent_race` 4 468, `gAdditional_models` 4 000,
`gGroove_funk_bindings` 3 840, `gWreck_array` 3 720, `gSmoke_column` 3 100, `gSkids` 2 800.

Not linked: BRender `core/pixelmap/quantize.c` (1 MB of colour quantiser tables, a tool),
`core/fmt/*` (3DS/ASC/BMP/GIF/IFF/NFF/TGA/VUE loaders: the game loads only BRender datafiles),
the OpenGL, 3dfx, DirectDraw and VESA drivers, Smacker, miniaudio, sockets.

## BRender heap (render tests, 32-bit PC, `port/mem_track.c`)

BRender alone, before any game data, at the start of the work: renderer objects
(BR_MEMORY_OBJECT_DATA) 212 KB, because `struct br_renderer` held 33 full renderer states
(6024 B each, 4992 B of them 48 lights): 198 828 B. With 8 + 8 (0.0.2): 26 KB in the render
test, 24.7 KB in the demo.

Render demo scene (`make demo-test`; 2 models: cube 24 vertices / 12 faces, ground 81 / 128;
7 materials; textures 64x64, 64x64, 48x48; shade table 256x32), peak 83 816 B:

| Class | Bytes at the peak |
|---|---|
| OBJECT_DATA (renderer, primitive library, stored states) | 24 660 |
| PIXELS (3 textures, shade table) | 18 896 |
| PREPARED_MODEL (2 models) | 10 408 |
| SCRATCH (grows to the largest need and stays; 32 767 at its own peak while preparing) | 8 228 |
| OBJECT, REGISTRY, STRING, lists, tokens, actors, materials, models | the rest |
| TOKEN_MAP (0.0.1: 11 780; gone in 0.0.2) | 0 |

## Render demo (0.0.2-0.0.4)

| | xBuddy image | XLBuddy image |
|---|---|---|
| flash (0.0.3: float x87 +20 KB of inlined helpers; 0.0.4: +1.7 KB, token index; `-x87double` 399 908 / 375 920) | 0.0.2: 397 972 B, 0.0.3: 418 160 B, 0.0.4: 419 836 B (21 %) | 0.0.4: 395 848 B |
| SRAM static (`.data` + `.bss`: depth buffer 65 536, BRender, board, TinyUSB) | 91 432 B of 196 352 (`-x87double` 91 392) | 89 344 B |
| heap (SRAM left after `.bss`) | 104 960 B, the scene needs 83 816 + block overhead | ~107 000 B |
| CCM (colour buffer 32 768, log) | 34 392 B of 65 536; the stack gets the other 31 KB | same |

256x128 8-bit, 16-bit depth, centred on the display (the other 3D window sizes need the heap
the demo leaves; DETAILS of the game's budget in HANDOFF.md, phase C). Display push: 256 x 128
x 3 B = 98 304 B per frame, at 5.25 MB/s about 19 ms (at most ~53 fps from the display alone).
Frame rates on a printer: **not measured yet** (HANDOFF.md, Next steps).

## Speed (M4 build under qemu-arm, `make m4-count`)

The render test compiled as the firmware (`m4-render-test`'s build), qemu-arm's execution log
streamed into `tools/render_test/m4_count.py`: the instructions of every executed code block
between the frame marks, i.e. one `BrZbSceneRender()` of a 320x200 frame with ~285 primitives
(cube + 12x12 ground, mostly small triangles). The milliseconds are a rough Cortex-M4 model
(1 cycle per instruction, +1 per load, +1 per block for its branch, no flash wait states):
compare versions by instructions, take the ms as +-30 % until the demo is timed on a printer.

| Scene | 0.0.3 instructions | est. ms | 0.0.4 instructions | loads | est. ms | |
|---|---|---|---|---|---|---|
| flat lit | 1 534 326 | 13.7 | 1 143 444 | 214 344 | 9.2 | -33 % |
| Gouraud lit | 1 595 952 | 14.7 | 1 250 218 | 294 604 | 10.2 | -30 % |
| texture 64x64 | 1 919 958 | 17.6 | 1 554 485 | 470 268 | 13.6 | -23 % |
| texture 64x64 lit | 1 919 910 | 17.3 | 1 501 992 | 501 534 | 13.3 | -23 % |
| texture 48x48 lit (AWTM) | 3 543 128 | 30.5 | 2 591 574 | 728 556 | 22.6 | -26 % |
| perspective 256x256 | 5 293 380 | 44.0 | 3 626 657 | 778 236 | 30.1 | -32 % |
| perspective lit | 5 763 734 | 47.5 | 3 768 659 | 827 988 | 31.1 | -34 % |
| texture 64x64 blended | 2 010 767 | 18.2 | 1 579 943 | 547 136 | 14.0 | -23 % |

(0.0.3 = the same code built with `-DCARMA_GLOBAL_REGS`.) What 0.0.4 changed: the x86
registers and flags of the transliterated span loops as locals (`X86_LOCAL_REGS`, loads
-30 to -50 %), `BrTokenType` by table, no 64-bit int-to-float call in the x87 stores.

Where the time goes now (all scenes): perspective scanlines 29 %, AWTM span loop 10 %, the
2^n textured span loops 19 %, triangle setup (`SETUP_FLOAT`, `x87_store_m64`,
`SETUP_FLOAT_PARAM`, `x87_add_*`) about 16 %, `TRAPEZIUM_ZI` (Gouraud) 5 %, flat 4 %. The span
loops still keep the original's memory variables (`work.tsl.*`, `workspace.c_*`) and reload
globals after every byte store (a `uint8_t` store may alias anything); `sized_params` and the
scan directions of the perspective loops are run-time values. Next: plain C span loops with
locals for the hot few, once the game's "prim" lines say which (HANDOFF.md, phase E).

## Double precision

Hardware floating point on the M4F is single precision only; `double` arithmetic is
software (`__aeabi_dmul` & co., tens of cycles each, division hundreds).

**BRender's rasterisers (fixed in 0.0.3).** pentprim's triangle setup is the original x87
assembly transliterated over an emulated FPU stack of `long double`: software double on the
M4F. `make m4-render-test` (the render test compiled exactly as the firmware, run under
qemu-arm, every `__aeabi_d*` call counted with `-Wl,--wrap`, callers named by addr2line):

| Scene (~285 primitives per frame) | double helper calls per frame, 0.0.2 | 0.0.3 | cost at 168 MHz (rough cycle table in `m4_linux.c`), 0.0.2 -> 0.0.3 |
|---|---|---|---|
| flat lit | 36 145 | 880 | 10.6 -> 0.2 ms |
| smooth lit | 39 662 | 857 | 11.7 -> 0.2 ms |
| texture 64x64 | 52 607 | 857 | 15.2 -> 0.2 ms |
| texture lit | 61 277 | 857 | 17.6 -> 0.2 ms |
| texture lit 48x48 (AWTM) | 75 302 | 857 | 21.4 -> 0.2 ms |
| perspective 256x256 | 62 561 | 857 | 18.1 -> 0.2 ms |
| perspective lit | 71 231 | 857 | 20.5 -> 0.2 ms |

Before: most in the triangle setups `SETUP_FLOAT` and `SETUP_FLOAT_PARAM` (`fpsetup.c`,
`pfpsetup.c`), then the perspective (`SETUP_FLOAT_UV_PERSPECTIVE`) and AWTM setups and the
rasterisers' own address setup. The fix (`engine/brender/x86emu`, `#ifdef
PRUSA_CARMA`): the FPU stack in `float`; the x87 idiom "add C = 1.5 * 2^e, store as double, use
the low word" (float to fixed point, e from 20 to 60) is kept as a tag on the register and
`FSTP64` builds the exact double with integer arithmetic; a tagged register plus or minus a
plain one stays tagged (address = C + base + stride * y); anything else would count
`x87_tag_misuse` (0 in every test). `SETUP_FLOAT_PARAM` is plain float C. Pictures: the float
version against upstream's `long double` build differs in at most 5 pixels per frame (0.01 %,
texel-edge rounding, textured scenes only); since 0.0.4 the PC, qemu and M4 builds of the
float version are bit-identical (`-ffp-contract=off`). `-DCARMA_X87_DOUBLE` builds upstream's
version.

What is left in the render test (about 860 calls per frame): `BrMatrix34Inverse` (408, the camera
per frame), newlib's double `sqrt`/`sin`/`cos` (BRender's `BR_SQRT` & co.), model preparation.

**The game.** The ARM probe still pulls double arithmetic from nearly every Dethrace file
(literals without `f`, `sqrt`/`sin`/`cos`/`fabs` of floats through the double functions,
explicit doubles). `-fsingle-precision-constant` removes only part of it (tested: still ~60
objects call double helpers). Measure with the game running (phase B), then: float maths
functions, `f` literals where the game's physics allows.

## Tests

| Test | What |
|---|---|
| `make unit-test` | `port/script.c` parser (good and bad scripts); BRender token table with prusa_carma's const predefined tokens and index: the dump (1162 lines: count, every token in walk order, every value 0-599 looked up, new tokens) must equal upstream's `token.c`'s |
| `make DATA=... host-test` | the game on the PC (ASan, UBSan), `tools/host_test/*.txt`: shots, "mem" and "prim" lines, peaks (datafile stack, renderer state stack, lights); not run yet (no data) |
| `make arm-probe` | size report above, `build/arm/report.txt` |
| `make render-test` | 8 synthetic BRender scenes (flat, Gouraud, textured 64x64 lit, unlit and blended, 48x48 lit, perspective 256x256 lit and unlit), 8 frames each: CRC per frame = `tools/render_test/golden.txt` (64 frames); "nodev"/"mem" modes (memory pixelmaps without a device) give the same CRCs; `RENDER_SCENE=<name>` runs one scene |
| `make qemu-render-test` | the same compiled for 32-bit ARM (Thumb-2, VFPv4 single precision, unsigned char) under qemu-arm: CRCs = `golden.txt` (0.0.4; before, a stale PC object made the PC the odd one out) |
| `make m4-render-test` | the same built as the firmware (arm-none-eabi, M4F, newlib-nano, `-O2`) under qemu-arm: CRCs = `golden.txt`, software double calls per frame and their callers, `x87_tag_misuse` |
| `make m4-count` | instructions per frame of that build (Speed above) |
| `make demo-test` | the demo scene with the printer's heap (`DEMO_HEAP=`), its peak, shots |
| `make bbf` | the render demo `.bbf` files (reproducible) |
