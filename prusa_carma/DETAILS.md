# Details: hardware, memory, measurements

State 0.0.7: the engine builds for the PC (headless test) and for Cortex-M4F (`make arm-probe`,
the whole game with board stubs, not runnable); the render demo firmware (BRender only) builds
for the printer. The game runs on the PC with the freeware demo (menus, a race, driving; The game
with the demo data below).

## Hardware against the game

| | Carmageddon (1997, DOS) | xBuddy / XLBuddy |
|---|---|---|
| CPU | Pentium 75-90 (from memory, not checked) | STM32F427, Cortex-M4F 168 MHz, single-precision FPU only |
| RAM | 16 MB (from memory, not checked) | 191.75 KB SRAM (DMA) + 64 KB CCM (CPU only), no external RAM |
| Code + data | CD + hard disk | 1919 KB internal flash behind the Prusa bootloader (the 8 MB external flash belongs to the official firmware) |
| Display | VGA 320x200 8-bit (or 640x480) | ILI9488 480x320 on SPI6 at 42 MHz, RGB666 = 3 bytes a pixel: 5.25 MB/s |
| Sound | Sound Blaster | beeper |

Display time per frame (push only, the drawing comes on top): 320x200 = 192 000 B = 37 ms
(at most 27 fps); 480x300 (x1.5) = 82 ms (12 fps); a 320x152 3D window = 28 ms. At 12 fps you do not so much
drive as receive postcards from your own crash.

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
  depth buffer 320x200x2 = 128 000 B: 320 KB before anything else at 320x200. That is more than the whole chip
  has: we have not switched the engine on and it is already sitting on the printer's face.
- Memory: every allocation goes through `DRStdlibAllocate(size, type)` (`common/drmem.c`);
  BRender uses it too once `InstallDRMemCalls()` ran. `type` = BR_MEMORY_* (1-45) or the
  game's kMem_* (129-245), names in `gMem_names[]`. The PC test counts per type.
- The action replay buffer is 15 MB minus 300 KB (`PDAllocateActionReplayBuffer`); every
  prusa_carma build passes `-noreplay`. Fifteen megabytes to watch yourself crash again, on a chip that can
  barely remember it happened once.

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
| 0.0.6: Dethrace's front-end screen tables const (`tInterface_spec`, mouse areas, flicettes, recopy areas: 142 of 145) | 914 KB | 156 KB |
| 0.0.6: more Dethrace tables const (`gGraf_data`, `gArrows`, `gKev_keys`, `gError_messages`, `gHeadup_image_info`, `gOpponent_mix`, the 4 keyboard ASCII tables) | 914 KB | 146 KB |
| 0.0.6: BRender's built-in fonts, image export tables, datafile struct descriptions, token-value templates without names or custom converters const | 914 KB | 136 KB (53 %) |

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

Static RAM 0.0.6: `.data` 16.6 KB, `.bss` 122.8 KB. Biggest left (all `.bss`, game state the
race needs, to size with game data): `gProgram_state` 13 528 (whole game state, includes the
player's `tCar_spec`), `gFace_list__car` 10 800 (collision face list), `gFonts` 5 292,
`gHeadups` 4 980, `gRace_list` 4 800, `gGuarantee_list` 4 800, `gCurrent_race` 4 468,
`gAdditional_models` 4 000, `gGroove_funk_bindings` 3 840, `gWreck_array` 3 720,
`gSmoke_column` 3 100, `gSkids` 2 800. `.data` left: tables the code writes (`gToggle_array`,
the radio buttons, two main menu specs, templates with custom converters) and small ones.

Kept writable on purpose (0.0.6): `mainmenu.c` `interface_spec2` (`time_out` set per call) and
`DoVerifyQuit`'s `interface_spec` (`first_opening_flic`); `racesumm.c` wrecks gallery
`mouse_areas` (`gBack_button_ptr` rewrites entry 1 with `memcpy`, found by the compiler with
`-Wdiscarded-qualifiers`); `br_font` itself (Dethrace builds its own fonts in it: only the
built-in fonts' arrays are const); token-value templates with `DEV()` entries (names resolved
into tokens at run time) or `BRTV_CONV_CUSTOM` entries (`pstate.c` custom converters set
`tep->mask`: found by `make render-test`, ASan, a write to flash).

Not linked: BRender `core/pixelmap/quantize.c` (1 MB of colour quantiser tables, a tool),
`core/fmt/*` (3DS/ASC/BMP/GIF/IFF/NFF/TGA/VUE loaders: the game loads only BRender datafiles),
the OpenGL, 3dfx, DirectDraw and VESA drivers, Smacker, miniaudio, sockets. A megabyte of colour quantiser on
this board would be a grand piano in a Bohunice lift.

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

## The game with the demo data (PC, `make DATA=build/data/carmdemo host-test`)

First run Dec 2026, after 0.0.7 (`data/carmdemo.zip`, `make demo-data`): `tools/host_test/boot.txt`
goes from the main menu through driver, skill, race (Top Gear Thrash) and grid into the race
(frame ~720) and drives with the numeric keypad to frame 1500, 320x200, the game's default
detail; no sanitizer error once `gCosine_array` had its 65th entry (CHANGELOG). Shots:
`build/host/boot/`, `build/host/boot-sheet.png`; numbers: `build/host/boot/run.log`.

Heap (`port/mem_track.c`, 32-bit PC):

| Phase | in use | peak |
|---|---|---|
| start (frame 1) | 587 400 B | 587 564 B |
| menus (frame 600) | 2 107 654 B | 2 527 816 B (FLIC menus: `kMem_flic_data` 1 MB at that peak) |
| race (frame 1500) | 8 471 541 B | 8 471 577 B |

The race's biggest memory classes:

| Class | Bytes | What |
|---|---|---|
| BR_MEMORY_PIXELS | 3 639 056 | textures and other pixelmaps, the 3 screens and the depth buffer (~0.3 MB) included |
| BR_MEMORY_PREPARED_MODEL | 1 850 472 | BRender's prepared models (track, cars, ...) |
| kMem_pratcam_flic_data | 552 622 | the driver's face in the corner (pratcam), plus 79 380 of sequences |
| BR_MEMORY_ACTOR | 289 168 | actor tree |
| BR_MEMORY_OBJECT_DATA | 286 892 | renderer objects |
| BR_MEMORY_OBJECT | 223 728 | |
| kMem_ped_array_stain | 207 024 | the pedestrian array (543 pedestrians on the demo track) |
| BR_MEMORY_VERTICES | 159 576 | |
| kMem_strip_image_perm | 127 975 | |
| BR_MEMORY_STRING | 95 908 | |
| kMem_flic_data_2 | 88 342 | |
| BR_MEMORY_FACES | 84 352 | |
| BR_MEMORY_MATERIAL | 69 660 | |
| kMem_ped_instructions | 60 540 | plus 35 280 sequences, 14 112 action lists |
| about 70 more classes | ~0.8 MB | |

Read-only data (textures, prepared models, vertices, faces, materials, pratcam, strip images,
pedestrian sequences) is about 6.3 MB of it, state about 2.2 MB.

Rasterisers in the race (~780 frames, 363 417 triangles, ~470 a frame; `prims race:` in the
log): lit 64x64 textures 276 831 (76 %), perspective 64x64 44 422 (12 %), perspective 256x256
11 110 (3 %), AWTM 10 801 (3 %), unlit 64x64 7 268 (2 %), Gouraud 5 620 (1.5 %); flat, lit
perspective and lit AWTM under 1 % each. The lit 64x64 span loop is the one 0.0.5 sped up most.

Peaks: datafile stack 15 of 64, renderer state stack 5 of 8 (no overflow), lights 1 of 8: the
0.0.2 cuts hold.

Files read (`file SIZE PATH` lines, each path once; `files TAG:` per `mem` step): boot 72 files,
122 KB; the menus 205 files, 3.6 MB (FLIC animations 2.8 MB, pixelmaps 0.6 MB); the race 232
files, 5.3 MB (pixelmaps 2.7 MB, text 0.98 MB, FLIC (pratcam) 0.70 MB, models 0.68 MB, actors
0.15 MB). The race's biggest: `PIXELMAP/CITYB.PIX` 654 KB (track textures),
`MODELS/CITYBNW3.DAT` 600 KB (track model), `PEDESTRN.TXT` 406 KB, `RACES/CITYB3.TXT` 207 KB,
`ACTORS/CITYBNW3.ACT` 139 KB, car and pedestrian pixelmaps of 80-160 KB each. Models grow when
BRender prepares them: 0.68 MB of model files are 1.85 MB of prepared models.

For the printer: the race wants ~8.5 MB of heap on the PC, the printer has about 0.1 MB after
the static RAM and a 3D window. The ~6.3 MB of read-only data must stay out of RAM: the internal
flash has ~1 MB left after the code, so an external store (an xFLASH cache as prusa_quake's
`-xflash`, or reads from the USB stick) and/or smaller data (64x64 textures at 32x32 are a
quarter; no pratcam saves 0.63 MB). The ~2.2 MB of state must shrink about twentyfold: fewer
pedestrians at a time, actors, renderer objects, strings (HANDOFF.md, phase C). Eighty-five sacks of shit into
a one-sack bag, and the customer wants blood in it too.

## The low memory mode and what a race writes (PC, `lomem.txt`, write tracking)

Dec 2026, measured before the shared `rand()` (`port/carma_rand.c`), which changed the races
after it (the same loading, other driving and kills; the sizes hold, the run-dependent counts
move a little). The game's own low memory mode (`-lomem`, `gAusterity_mode`, made for 8 MB PCs; the
test scripts take game options with an `args` line) halves the race:

| | default (`boot.txt`, frame 1500) | `-lomem` (`lomem.txt`, frame 1400) |
|---|---|---|
| race heap in use | 8 471 541 B | 4 508 624 B |
| BR_MEMORY_PIXELS | 3 639 056 | 1 798 272 (track `CITYB8.PIX` 307 KB instead of `CITYB.PIX` 654 KB, cars `*8.PIX`) |
| BR_MEMORY_PREPARED_MODEL | 1 850 612 | 1 430 136 (track `CITYB83.DAT` 458 KB instead of `CITYBNW3.DAT` 600 KB) |
| pratcam, strip images, FLIC data 2 | 552 622 + 79 380, 127 975, 88 342 | none |
| pedestrians (array) | 543 (207 024) | 270 (81 168) |
| actors, renderer objects + data | 289 168, 223 728 + 286 892 | 173 476, 189 808 + 277 260 |
| files a race reads | 232, 5.4 MB | 135, 2.5 MB |

What the mode changes (`gAusterity_mode` in `engine/dethrace`): the first of the three
pixelmap and material lists in car and track files (low detail; the others are 320x200 and
640x480), no pratcam, one size of speedo, tacho and gear images, no cockpit and hand images, no
grid icons, half the pedestrians (every other one dropped, no 200 spare slots) and one power-up
pedestrian type, no cops, rigid cars (no crush data, no kept or updatable car models, no
undamaged copies), no soot on burning cars (`SmudgeCar`), no second track pass in
`RenderAFrame`. Pedestrians and blood stay (`game` lines: 5 kills, gibs, blood trails; HANDOFF.md,
Decisions).

**Write tracking** (`--write-track`, port/mem_track.c; script step `freeze`; report
`tools/host_test/write_report.py`, written by `make host-test` as
`build/host/<script>/write_report.txt`): every block on pages of its own, all made read-only at
the race start (frame 725), each page's first write counted with its writer and the block's
allocation site. `lomem.txt` (675 frames of driving, 5 kills):

- frozen at the race start: 4 507 012 B in 9 330 blocks;
- written afterwards: **587 574 B** in the written pages (631 550 B in the written blocks),
  growing with new parts of the track (381 KB after 75 frames, 431 KB after 275, 541 KB after
  475); new blocks: 680, 29 776 B (gibs, skids);
- never written: **3.88 MB**: textures 1.41 MB (`DfBlockReadBinary`), prepared models 1.36 MB,
  stored renderer states 184 KB and primitive states 142 KB (BRender's per-material objects),
  actors 141 KB, materials 65 KB, strings 59 KB, pixelmap headers 33 KB, the rest small.

The written part (lomem.txt, bytes of the written pages):

| What | Bytes | Who writes |
|---|---|---|
| depth buffer, back screen | 102 400 + 64 052 | the renderer (the printer has its own buffers) |
| pedestrian array | 81 168 | `MungePedestrians` (all 270 every frame) |
| prepared models of skid marks and gibs | 73 152 | `StretchMark` (100 skid mark models), `PedModelUpdate` |
| stored renderer states | 72 240 | the renderer's cache save on a material's first draw |
| opponent car specs | 34 060 | `ProcessThisOpponent` (5 cars, 6.8 KB each) |
| actors | 32 116 | skids, pedestrians, gibs, moving track objects (groovidelics) |
| vertices, models, faces of skid marks and gibs | 51 424 | `StretchMark`, `PedModelUpdate` |
| BRender scratch | 20 480 | the car shadow's model, prepared every frame (`ProcessShadow`) |
| primitive states, renderer | 20 304, 16 384 | first-draw cache saves; the renderer's state stack |
| non-car objects, groovidelics, opponents | 4 096, 6 144, 4 096 | |

Default mode, `peds.txt` (10 kills): frozen 8 470 829 B, written 737 330 B (pages), new 25 148 B.

Before the BRender change of Dec 2026 (pentprim `partSet`: no new major timestamp when the game
sets the same output buffers again; `StateCopyToStored`: the valid mask only written when it
changes) the stored states were written after every draw and their caches redone every frame:
173 of 373 stored states written in a low memory run then, 95-105 since (a material's first
draw only).

**A profile against another race** (`--write-enforce`: the blocks written in one run stay
writable, every other block is frozen, so the next run's writes are the profile's misses;
`write_report.py --profile`): the profile of `lomem.txt` (989 blocks, 631 550 B) against
`lomem_crash.txt` (the same start, other driving) misses 82 blocks, 34 720 B: first draws of
materials the profile run never saw (renderer stored states 19 264 B, primitive states
10 368 B), pedestrian, skid and knocked-over object actors, 3 skid mark models, a string. With
BRender no longer saving caches into read-only stored states (`carma_mem_is_readonly()`,
softrend `v1model.c`: the cache is redone at each draw there instead): 30 blocks, 5 088 B, all
of kinds that move (pedestrians, skid marks, non-car objects). So the split should follow the
kind of object (everything a pedestrian, skid mark, gib, non-car object or car owns in RAM),
with the profile on top, not one run's profile alone. Mendel counted his peas for years to learn what goes
where; we count pedestrians' bytes, which is the same science with more screaming.

**Static variables** (`--write-statics`: the freeze also makes the executable's `.data` and
`.bss` read-only; `make host-pages` links the PC test with every variable on pages of its own
(`tools/host_test/page_align.py`: `-fdata-sections`, `objcopy --set-section-alignment`), so
each written page is one variable; `write_report.py --arm build/arm/probe.elf` sizes them as
the printer build has them): `lomem.txt` writes **238 variables, 50 258 B**; **1 192 variables,
87 592 B** are never written after loading (of the probe's 136 KB). Written: `gProgram_state`
13 528 (the player's car spec is in it), `gFace_list__car` 10 800 (collision faces), `gHeadups`
4 980, `gSkids` 2 800, `gSparks` 2 048, BRender's `v1db`, `fw`, `scache`, clip buffers, the
pedestrian gibs, smoke, shrapnel, matrices. Never written here: fonts 5 292, the race and
guarantee lists 4 800 each, `gCurrent_race` 4 468, `gAdditional_models` 4 000, groove/funk
bindings 3 840, the wreck gallery 3 720, `gSmoke_column` 3 100 (written when a car burns: one
run is not every case), the menu giblets, FLIC tables.

**The code a race runs** (`make host-cov`: the PC test built with `-finstrument-functions`,
`port/func_trace.c` records every function entered after the script's `freeze`;
`tools/host_test/code_report.py` names them and sizes them in the M4 build, `build/emu/carma.elf`):
`lomem.txt` enters 839 functions, **332 144 B of the 867 842 B of functions (38 %)**. Never
entered: the loaders (`loading.o` 26 KB, `datafile.o`, `v1dbfile.o`, the lexer), the menus and
screens (`racestrt.o` 14 KB, `racesumm.o`, `newgame.o`, `options.o`, `intrface.o`, `flicplay.o`),
network play, save/load, replay, BRender's 24-bit lighting (`light24.o` 26 KB), rasterisers the
race does not use (`perspz.o`, `zb8p2ulb.o`, `l_piz.o`), sound (S3), most of the C library (101 KB
without an object in the map). One run is not every path (race end, wasted, the pause menu),
so a printer image needs a margin over the 332 KB. The rest of the code just lies there, seeing about as much
action as a lifer in the Špilberk dungeons.

**Data reduction: textures at half size** (`tools/data/halve_textures.py`, `make
demo-data-half` -> `build/data/carmdemo-half`: every power-of-two material texture of at
least 64x64 halved by keeping the top-left pixel of each 2x2 block; 327 textures, 2.0 MB ->
0.5 MB of pixels in the demo's files): `lomem.txt` runs the same (same kills, same writes:
the textures do not touch the game's logic), the race heap 3 961 808 B instead of 4 508 624
(pixels 1 251 456 instead of 1 798 272); the pictures barely change (buildings the same,
the road a little blockier). A quarter (`--min 16` on the halved data) saves another 138 KB
(3 823 568 B) and shows: blurred buildings, striped roads. The štatl as seen after the eleventh škopek, which
some of us would call authentic.

**The printer's cuts as switches** (`port/carma_tune.h`, compile time, upstream defaults):
`CARMA_SKIDS` (skid marks), `CARMA_PED_DIVISOR` (the low memory mode keeps one pedestrian in
this many; upstream 2), `CARMA_MAX_OPPONENTS`, `CARMA_SCRATCH_FLUSH` (BRender's scratch buffer
freed at the race start). `make HOST=build/host-cut CARMA_DEFS="-DCARMA_SKIDS=24
-DCARMA_PED_DIVISOR=4 -DCARMA_MAX_OPPONENTS=2 -DCARMA_SCRATCH_FLUSH=1"` on the half-size
textures, `lomem.txt`: race heap 3 508 172 B (135 pedestrians, 2 opponents); written after the
start 335 730 B in pages, 166 KB of it the PC's depth buffer and back screen, so **~170 KB of
game heap**: pedestrians 40 812, prepared models of skid marks and pedestrians 27 072, the
renderer's scratch for the model drawn 17 268 (`V1Faces_ScratchAllocate`, sized by the biggest
model), the renderer's state stack 16 384, actors 14 136, 2 opponents' specs 13 624, skid and
pedestrian vertices/models/faces 19 104, opponent array 4 096, groovidelics 4 096, stored and
primitive states 7 408. Blood still there (1 kill in this run's circling with fewer
pedestrians, blood trails in 100 frames).

**Prepared models** (`models` lines, `port/host_probe.c`): the low memory race has 262
prepared models, 1 327 groups, 12 589 faces, 21 901 vertices, 1 413 812 B. BRender 1.3.2 keeps
per face the vertex numbers (6 B), edges (6 B, only for edge drawing), the plane equation
(16 B), a colour (4 B), user word (2 B) and flags (1 B): 35 B; per vertex position (12 B),
UV (8 B), normal (12 B), colour (4 B) and user word (2 B): 38 B; vertices 832 KB, faces 440 KB,
groups and alignment the rest. Dethrace reads the plane equations and positions for collisions
(`finteray.c`, `raycast.c`), the group's material (`user`), and vertex colours and user words
of cars (`spark.c`, `loading.c`). A compact format (16-bit positions and UVs with a scale per
model, 8-bit normals, a compact plane equation, no edges, no user words or colours where unused:
~14 B a vertex, ~20 B a face) would take ~0.67 MB.

Since (Dec 2026, cut configuration, flash data in `make snapshot-check`): normals in bytes,
no edges in models of more than 4 faces, arrays aligned to a pointer, the track's models
compacted (`BrModelCompactPrepared`): 24 B a vertex and 23 B a face are left in a compacted
model (position 12, UV 8, normal 4; vertex numbers 6, plane equation 16, flags 1), 848 KB of
prepared models in flash. Measured with `-DCARMA_PREP_STATS` (`prep` and `prepg` lines, the
low memory race's 116 models, 1 130 groups, 19 720 vertices before the race start):

- every vertex and face colour is zero; the biggest group has 576 vertices and 288 faces;
- 96 models are `BR_MODF_UPDATEABLE` when prepared (BRender's file loader sets it), so
  BRender keeps their user words; Dethrace frees the track's originals itself
  (`DodgyModelUpdate`, 92 models in this race) after looking up each group's material
  through `face_user[0]`, which is where the compaction runs;
- UV range per group: <= 32 for 84 % of the vertices, <= 128 for 93 %, up to 1 132 (the
  track's road strips; per model too, so 16-bit UVs need a scale and offset per group, or
  floats kept for the wide groups: a 1 024 range in 16 bits is 1/64 of a repeat);
- position range per axis: <= 32 units in a group for 81 % of the vertices, <= 64 for 99.6 %;
  per model <= 128 units (the track's columns 64-128), so a scale per model gives steps of at
  most 0.002 units.

**Code at `-Os`** (Dec 2026, the emulated build with the cuts): all code at `-Os` (`make
EMU=build/emu-os CARMA_DEFS="<cuts> -Os"`) takes `.text` 869 984 -> 753 048 B (-13 %), with the
rasterisers slower. The game's own code alone (`DETHRACE/`, BRender and the platform at `-O2`:
`EMU_DR_OPT=-Os`, the emulated build's default since): `.text` 877 472 -> 809 184 B over the
whole game, the race's functions 335 870 -> 306 204 B; the printer image's code 434 -> 409 KB
and constants 232 -> 229 KB (`make snapshot-check`, 0 misses); a race frame 8 809 756 ->
8 778 043 instructions (-0.4 %: no slower), the boot race the same.

**RAM, 20 Dec 2026** (cut configuration, `make snapshot-check`; MEETINGS.md has the budget):
- *Pedestrians in two parts.* The PC test copies the pedestrian array at the race start and
  compares it after every frame (`pedfields` lines, `port/host_probe.c`): over `boot`, `peds`,
  `lomem` and `lomem_crash` a race changes 57-105 of a pedestrian's 228 bytes. Taking out of
  `tPedestrian_data` every field nothing but loading writes (the compiler lists each access:
  378 in `pedestrn.c` alone, none elsewhere) leaves 25 fields, 64 B: height, x range, credit
  value, sounds, the instruction, action and sequence lists and counts, the impact actions,
  kind, cloned flag, acceleration. They live in `gPed_const` (`dr_types.h` `tPed_const`,
  `pedestrn.h` `PED_C()`: the same index as the pedestrian), a block the race never writes, so
  the profile puts it in flash; the magic number stays first in the RAM part
  (`ActorIsPedestrian` reads it through any actor's `type_data`). 177 pedestrians + 2 slots:
  the RAM array 40 812 -> 29 356 B, flash +11 456 B, code +1.5 KB (the index in every access);
  the low memory drives' 136 and 156 screenshots byte for byte as without the split.
- *Groups of at most 128 vertices.* softrend works each group's vertices out into BRender's
  scratch buffer (64 B a vertex + 4 B a face): `-DCARMA_SCRATCH_STATS` names the biggest group
  drawn in the drives, the player's car (`EAGLE.DAT`, 255 vertices, 158 faces: 17 216 B), but
  a track model holds one of 576 vertices (38 KB) that the drives never drew. `PrepareGroups`
  now gives faces a chunk number within their material (corners counted by vertex and normal,
  a new chunk when a face would not fit) and splits groups there: the scratch 8 676 B at most,
  prepared models 710 020 -> 713 852 B (shared vertices stored twice), the cars' models in
  flash (the low memory mode's cars are rigid), the same screenshots.
- *Face list and debris.* `gFace_list__car` is a ring each car appends the track faces in its
  box to (72 B an entry): in four drives the biggest box held 33 faces, and the ring filled
  about once in 100 frames with 150 entries, 1-2 times with 100 (the other cars find their
  faces again), the screenshots the same: 100 entries (-3.6 KB). 8 pieces of debris instead of
  15 (actor and state, -1.2 KB).
- *Stack.* `run.py --stack-mark` fills the free stack below the restored SP and reports the
  lowest word written: both drives reach 12 360 B below the top of the RAM (440 B in use at the
  snapshot point). With the board's interrupts ~14 KB.
- *Board layer.* The render demo's map: `platform/` 1.1 KB of statics (LCD, touch, LEDs, sound,
  knob), TinyUSB's host 2.0 KB, newlib 0.8 KB.
- *Car specs.* `tCar_spec` is 6 812 B; its biggest parts are the headup slots (`[2][20]`, 1 600 B)
  and the parts shop data (`power_ups[3]`, 732 B), which `LoadCar` fills for the player's car
  only and which a race only reads (`displays.c`; `racestrt.c` is the menus); then the damage
  units (528 B), the pursuit trail (324 B), power-up timers, safe positions and the per-detail
  actors, all written. With `CARMA_CAR_CONST` the two are pointers to blocks of their own (the
  same indexing): every spec 2 324 B smaller, the player's blocks in flash: -6 972 B of RAM, the
  low memory drives' screenshots the same.
- *Groups of 64 vertices* (the cut configuration since): the scratch 4 388 B, prepared models
  725 916 B (+12 KB over 128), one pixel of 64 000 apart in one shot of each drive (a depth tie,
  the order of faces in a material changed).
- *AI tables.* `gProgram_state` (13.7 KB upstream) holds the player's car spec and
  `AI_vehicles`: 5 opponents and 10 cops of 400 B each, cop start points. The low memory mode
  reads no cops (`opponent.c`), and the cut configuration races 2 opponents: with the tables at
  2 and 1 (`CARMA_AI_COPS`) `gProgram_state` is 6 284 B. The full mode then keeps the first cop
  of a track's (boot and peds drives: other races, the same kills).
- *Opponents' table.* `gOpponents` holds all ~30 opponents of the game (names, mug shot and
  car file names, text chunks, network availability: 5.4 KB); a race writes only `dead` (crush.c)
  and `psyche.grudge_against_player` (opponent.c), so those two moved to `gOppo_live`
  (`OPPO_LIVE()`, 32 accesses rewritten) and the table goes to flash: -5.1 KB of RAM.
- *Headup texts.* 15 headups with a 250-character text each and 4 queued with 256: with 64
  characters (bounded copies in `displays.c`) 3.6 KB less; no message of the drives is longer. Anyone who
  needs more than that to say "you flattened him" should be writing for the Brno tourist office.
- *The budget, computed.* `tools/emu/ram_budget.py` (the end of `make snapshot-check`) adds the
  profile's RAM blocks without the PC's screens (130.1 KB), the race's own allocations at their
  peak (5.3 KB), the split build's written statics from its map (game 42.4 KB, C library 3.1 KB;
  the PC test's 9.1 KB left out), the 3D buffers at 192x120 (67.5 KB), the measured stack + 2 KB
  and the board layer (3.1 KB): 265.5 KB, 9.8 KB over 255.75 KB. The game's statics had been
  counted low before (~36-42 KB; the map said 48 KB before the AI tables and headups went).

**The C library in the image** (20 Dec 2026, `tools/emu/libreach.py`): newlib, libm and libgcc
put 97 KB of code into the emulated build (the printf and scanf families with `strtod` and
`dtoa` ~42 KB). From the race's functions (the coverage list), through every call, branch and
literal-pool word, a race reaches 48.5 KB of it, plus library functions whose entry address is
a word in the image's data or the snapshot's live RAM (4: stdio's hooks and the like; old return
addresses on the dead stack are not pointers: a stale one equal to `_strtol_r`'s entry, right
after a call that does not return, was the one false alarm). Out of the image: the scanf family
(main's argument parsing calls it, and main is only on the stack at the snapshot point),
`strtod`, `qsort`, time and locale, `pow`/`exp`/`log`, the unwinder, 64-bit division: `.text`
410 336 -> 363 240 B. The printf family stays: the headups' `sprintf` and `dr_dprintf`. `printf` survives
everything, like the cockroaches in the halls of residence at Kohoutovice.

**Pixels in flash** (Dec 2026, cut configuration, `-DCARMA_PIX_STATS` "pix" lines joined with
`build/snapcheck/alloc.profile` and the run's "file" lines): 342 blocks, 870 KB before the
loading screen and the map view's picture left (128 KB). Registered (597 KB): shade, fog and
blend tables 92 KB, the cops' pedestrian sprites (`COP*.PIX`, 14) 88 KB, flames (`flm*`, 40)
54 KB, the Eagle's textures 33 KB (`EAGLBNT.PIX` loaded twice, 16 KB each), gibs, explosions,
crane and other track textures, the 64x64 surface textures (road, sand, snow, mud, oil, the
skid and blood smears). Not registered (273 KB): the headup messages (`RACEOVER`, `DESTROY`,
`2XCOMBO`..., 4-7 KB each), fonts (`MEDIUMHD` 18 KB, the coloured heads, `NEWHITE`, `NEWRED`),
`BLUEGIT.TAB` 16 KB, `DEPTHCUE`/`FOG`/`ACIDFOG.TAB`, two cockpit hands (`HANDS05R`/`06R`).

## The printer's image (0.0.9)

**Compacted track models** (`BrModelCompactPrepared`, `core/fw/ddi/formats.h`; the printer
configuration's low memory race: 124 models, 1 165 groups, 10 967 faces, 18 018 vertices):

| Step | Prepared models, bytes |
|---|---|
| 0.0.8 (16-bit positions and UVs, normals in bytes) | 672 742 |
| no plane equations, normals or UVs nobody reads, vertices welded again | 420 782 |
| vertex numbers in bytes, no edges, no all-zero face flags | 381 330 |
| 28-byte group records | **342 054** |

A face costs 3 B (was 23), a vertex 10 B (6 position, 4 UV; was 14), a group 28 B and 16 B of offsets
(was 64 and 16). Switches (`port/carma_tune.h`): `CARMA_COMPACT_EQN` 1 keeps the planes,
`CARMA_COMPACT_UNREAD` 1 the normals and UVs, `CARMA_COMPACT_FACE8` 0 the 16-bit vertex numbers,
`CARMA_COMPACT_RECORD` 0 whole groups. Drawing is exact (0 of 292 pictures differ with the planes kept
for collision). Collision works a face's plane out of its gridded vertices, so the cars settle ~1/1000
of a unit differently and the scripted drives go elsewhere: of 2 000 faces near a car 0 were decided
differently, the worst normal's dot product was 0.9999955; two sliver faces (areas 0.002 and 0.00017)
flip. Cost: +1.1 % instructions for the same scene (6 211 383 -> 6 280 632). Two slivers change their minds,
which is still a better record than any city council. Such a model has
`groups == NULL`: race code reads it through `carma_group()` only. Left: 8-bit or constant axes per
group, ~28 KB.

**Instructions a frame** in the printer configuration (192x120, no cockpit, no sky): 3.9 million at frames
1001-1003 of the boot script, 6.3 million at frames 760-762 (a busy scene): ~30-50 ms by the model of
"Speed of the game on the M4", and a picture takes ~27 ms to send, part of it while the game computes.
Instruction counts do not lie, which is more than can be said for the clock on náměstí Svobody, a black
granite marital aid that has yet to tell a living soul the time.

**Which code is in the image, and how we know that none is missing** (0.0.13). A function gets in when a PC drive
entered it, when such a function calls it by name (`tools/printer/callees.py`), or when
`tools/printer/printer_code.txt` says so. One that is only called through a pointer and that no drive met fell through
all three; on the printer the call is a bus fault which `port/xb_log.c` answers with 0, and the game drives on
without whatever it was. Two nets under that now:

| Net | What it catches | 0.0.12 | 0.0.13 |
|---|---|---|---|
| `tools/printer/pointers.py` | pointers in the image's code, tables, flash data and RAM to a function outside it | 1 231, nobody had counted | 953, each with a reason in `not_called.txt` |
| `carmahost --draw-materials` | drawing code: each of the race's 298 materials once across the picture's edges, once small | - | 13 functions no drive had entered |
| `carmahost --play powerups`, `laps`, `peds`, `cars` | the ends of all 46 power-ups, and the three ways to win | - | 9 functions more |
| `carmahost --play water`, `chase` | cars dropped into the river, and an opponent that hunts without physics right up to the player | - | the splashes, and the end of the line of sight, where the original calls its debugger |
| `tools/emu/more_drives.py` | drives the image was *not* made from, against its lists: code, static variables, heap blocks, the race heap | - | 52 first (nos. 100-151): 2 splashes and that debugger call. Since then 51 more (nos. 200-250), 4 hunts and 4 baths (`--play chase`, `water`): nothing |

What a material needs is decided by its flags and its texture: lit or not, by its own colours or a lamp's, both
sides or one, perspective or not, and for a texture of 16, 32, 64, 128 or 256 pixels a rasteriser of its own; any
other size takes the general one. The race has one lamp (a sun), no fog, no see-through materials, and 2 of 256x256 (the
bonnet of the Eagle, which only the driver could admire if we had not sawn off the cockpit).

## Collisions (0.0.13)

A collision with n contact points is n equations for n forces (`DoCollide()`, `CollCheck()` in `car.c`). Points that push against
each other make them as good as singular: the determinant is tiny against the product of the diagonal, and the forces are
huge against the speed that is to be stopped. 43 random drives of 2 500 frames, solutions with every force positive:

| determinant / product of the diagonal | with 2 points | with 3 points | force per speed, at most |
|---|---|---|---|
| 0.1 to 1 | 40 390 | 20 557 | 7 |
| 0.01 to 0.1 | 2 157 | 729 | 60 |
| 0.001 to 0.01 | 15 | 349 | 259 |
| 1e-4 to 1e-3 | 2 | 6 | 1 712 |
| 1e-8 to 1e-4 | 0 | 10 | 52 581 |
| less (upstream leaves those alone) | 0 | 572 | - |

Below 0.001 one of the points is left out (`PointsFight()`). Precision is not to blame: the worst contact seen gives 5 127 m/s
in single precision, as on the printer, and 7 457 in double and in the x87's. It is geometry, the same that shoots a
cherry stone. Top speeds in 64 honest drives, falls from the roofs and gravity from Jupiter included: 179 m/s, 57 rad/s; `TameCar()`
stops a car at 500 m/s or 200 rad/s, which nothing has reached since. For comparison, the šalina to Bystrc does 14 m/s and
has never been known to leave the atmosphere.

## Blood (0.0.10)

All of it under `CARMA_BLOOD` and friends (`port/carma_tune.h`; the printer's values in the Makefile,
`PRINTER_DEFS`). For the pathologist, organ by organ:

| What | Where | How |
|---|---|---|
| spurt | `spark.c` `BloodSpurt()`, called by `BurstPedestrian()` | 14 of the 32 sparks (20 when the poor sod explodes) thrown up to 2.5 m high and along the car's way; colour 2 or 3 of a spark = drawn in palette red 2 or 9 through a table of 256 equal bytes; a second line 5 cm beside the first |
| dripping pieces | `MungePedGibs()` | each flying piece lets a drop go in 4 frames of 100 |
| puddle | `skidmark.c` `BloodSplat()` | the floor under the body by `FindFace()`; a splat of 0.2-0.44 units and two smaller ones the way the car went; a 32x32 texture made by `InitSplat()` while loading, since the demo has none |
| tyres | `CARMA_BLOOD_TRAIL` 3 | the wheels stay bloody three times as far |
| the display's frame | `xb_game_io.c` `gore_splash()` | three blots of `lcd_fill()` a kill in the 48-pixel margins, never on a HUD field (`make unit-test` kills 2 000 people to check that) |

**One model for all marks** (`skidmark.c`): a mark's four corners differ only in where the texture starts
and ends along it. So one prepared model does for all of them, its actor's matrix says where and how
long, and a custom drawing callback (`DrawSkid()`) writes the two texture coordinates into the prepared
vertices right before each mark is drawn. A mark is an actor (92 B) and a `tSkid` (36 B) now, not a model of
its own as well. One mattress, fifty-six customers, sheets changed in between: any hotel by the station.

## Render demo (0.0.2-0.0.7)

| | xBuddy image | XLBuddy image (`make bbf-xl`, not released for now) |
|---|---|---|
| flash (0.0.3: float x87 +20 KB of inlined helpers; 0.0.4: +1.7 KB, token index; 0.0.5: +7 KB, span loop copies; 0.0.7: +10 KB, perspective copies) | 0.0.2: 397 972 B, 0.0.3: 418 160 B, 0.0.4: 419 836 B, 0.0.5/0.0.6: 426 876 B, 0.0.7: 436 860 B (22 %) | 0.0.7: 412 872 B |
| SRAM static (`.data` + `.bss`: depth buffer 65 536, BRender, board, TinyUSB) | 0.0.6: 88 000 B of 196 352 (0.0.5: 91 432; `-x87double` 87 960) | 85 912 B |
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
Each version measured from its own commit with the same test (0.0.3: 6b75cba, 0.0.4:
c2311d7, `git worktree` + the current `render_test.c`/`m4_linux.c`). An estimate with +-30 % on it is what a
bloke says about his own length, so trust the instruction counts.

| Scene | 0.0.3 instructions / est. ms | 0.0.4 | 0.0.7 (0.0.5 but perspective) | 0.0.7 against 0.0.3 |
|---|---|---|---|---|
| flat lit | 2 261 208 / 19.1 | 1 485 434 / 11.8 | 891 677 / 6.6 | -65 % (ms) |
| Gouraud lit | 2 475 210 / 20.8 | 1 574 800 / 12.7 | 973 040 / 7.1 | -66 % |
| texture 64x64 | 3 301 782 / 27.7 | 1 955 984 / 16.6 | 1 151 744 / 9.2 | -67 % |
| texture 64x64 lit | 3 812 380 / 31.7 | 2 253 307 / 19.1 | 1 403 442 / 11.4 | -64 % |
| texture 64x64 blended | 3 594 650 / 30.4 | 2 164 298 / 18.3 | 1 220 527 / 9.8 | -68 % |
| texture 48x48 (AWTM) | 4 411 956 / 37.3 | 3 158 726 / 26.7 | 2 174 201 / 18.3 | -51 % |
| texture 48x48 lit (AWTM) | 4 738 226 / 40.2 | 3 399 218 / 28.9 | 2 378 608 / 19.8 | -51 % |
| texture 48x48 blended (AWTM) | 4 514 404 / 38.4 | 3 286 831 / 28.1 | 2 212 172 / 18.9 | -51 % |
| perspective 256x256 | 6 837 276 / 55.7 | 4 381 612 / 35.7 | 3 658 782 / 28.6 (0.0.5: 4 304 158 / 35.0) | -49 % |
| perspective lit | 7 298 976 / 59.8 | 4 648 688 / 37.8 | 3 900 956 / 30.8 (0.0.5: 4 568 072 / 37.1) | -49 % |

(The 0.0.4 release notes quoted -23 to -34 % from a counter that read only the first 32 bytes
of each code block; fixed in 0.0.5, the table above is the corrected one.)

What changed:
- 0.0.4: the x86 registers and flags of the transliterated span loops as locals
  (`X86_LOCAL_REGS`), `BrTokenType` by table, no 64-bit int-to-float call in x87 stores.
- 0.0.5: the span loops of the flat, Gouraud, 2^n textured (lit, unlit, blended) and AWTM
  rasterisers in plain C on locals (`CARMA_C_SPANS`, bit for bit the transliterated arithmetic,
  a copy per scan direction and texture size 16-256); the triangle setup `SETUP_FLOAT`
  (`fpsetup.c`) and the first-scanline address setup of the rasterisers in float C
  (`CARMA_C_SETUP`), the fixed-point stores through the emulation's own code
  (`x87_magic_store_*`, now inline).
- 0.0.7: the perspective scanlines in plain C (`persp_span`, `fti8pizp.c`): the incremental
  division state in locals, a copy per scan direction and u/v stepping mode (the texture size
  stays a run-time value: a copy per size too would cost ~36 KB of flash).

Where the time goes now (0.0.5 profile, all scenes): perspective scanlines 25 % (0.0.7: -18 %),
AWTM span loops 18 %, 2^n span loops 13 %, triangle setup about 15 % (`SETUP_FLOAT` of the
perspective path and `SETUP_FLOAT_UV_PERSPECTIVE` are still emulated, `SETUP_FLOAT_PARAM`,
`x87_store_m64` from the perspective setup), Gouraud and flat 5 %. In the perspective scenes
(0.0.7) the setup is now a quarter of the frame.

## The render demo on a printer (0.0.8, Dec 2026)

Measured by Kerny on an xBuddy printer (model not given; every xBuddy has the STM32F427 at
168 MHz and the same display), the 256x128 demo (`port/demo_scene.c`), the times it shows:
"render" is `BrZbSceneRender()`, "display" the push of the picture to the screen.

| Scene | float (default): render ms / display ms / fps | x87double: render / display / fps | float saves |
|---|---|---|---|
| 1 flat lit | 5.2 / 18.8 / 38.7 | 11 / 18 / 31.2-31.4 | 5.8 ms (53 %) |
| 2 smooth lit | 5.1-5.2 / 18.8 / 38.7 | 10.5 / 18.8 / 32 | 5.3 ms |
| 3 texture 64x64 | 5.1 / 18.8 / 38.7 | 12.2-12.4 / 18.8 / 30.1-31 | 7.2 ms |
| 4 texture lit | 7.3-7.5 / 18.8 / 35.7-37 | 13.3-13.5 / 18.8 / 29-30.1 | 6.0 ms |
| 5 texture lit 48x48 (AWTM) | 13.4 / 18.8 / 29.2-33.4 | 19.1-19.6 / 18.8 / 24.9-29.1 | 6.0 ms |
| 6 perspective | 13.2-15 / 18.8 / 27.9-29.3 | 19.6-20.4 / 18.8 / 24.3-24.7 | 5.9 ms |
| 7 perspective lit | 15.6-16.3 / 18.8 / 27-27.8 | 20.7-21.6 / 18.8 / 23.5-24.3 | 5.2 ms |

x87double, scene 1: heap 66 KB (peak 74 KB), free stack 26 456 B.

**The model against the printer** (float; the render test's scenes at the demo's size: `make
M4RENDER=build/m4-render-256 CARMA_DEFS="-DRT_W=256 -DRT_H=128" m4-count`; the demo animates the
same kinds of scene, not the same frames):

| Scene | instructions a frame | model ms | printer ms | printer / model |
|---|---|---|---|---|
| flat lit | 612 928 | 4.73 | 5.2 | 1.10 |
| smooth lit | 640 158 | 4.84 | 5.15 | 1.06 |
| texture 64x64 | 758 205 | 6.13 | 5.1 | 0.83 |
| texture lit | 908 642 | 7.42 | 7.4 | 1.00 |
| texture lit 48x48 | 1 706 504 | 14.05 | 13.4 | 0.95 |
| perspective | 2 632 925 | 20.37 | 14.1 | 0.69 |
| perspective lit | 2 775 955 | 21.61 | 15.95 | 0.74 |

(The x87double counts of the same run, 2.6-5.6 M instructions a frame, are inflated by the
build's counters around every double helper, `count_caller` and `__wrap___aeabi_*` ~30 %: no
calibration from them.)

What follows:
- The model (1 cycle an instruction, +1 a load, +1 a code block) holds within -17/+10 % for flat,
  Gouraud, 2^n and AWTM textures. The perspective scenes run ~30 % faster than modelled: below one
  cycle an instruction is not possible on the M4, so the demo's perspective frames are lighter
  than the test's. Instruction counts stay the measure between versions; milliseconds from them
  are good to about +-20 %, pessimistic for perspective-heavy frames such as the race.
- The float triangle setup (the default since 0.0.3) saves 5-7 ms of a ~285-primitive frame on
  the real CPU, 20-25 us a primitive, half of the flat frame. The x87double variant has served
  its purpose: it stays a switch (`CARMA_X87_DOUBLE`), `make bbf` need not build it.
- The display push costs 18.8 ms for 256x128 whatever the scene (0.57 us a pixel), more than the
  rendering in every scene, and it does not overlap the rendering: a frame costs render + display
  + ~1.5-2 ms (fps against the two times). At the game's 320x200 the push alone would be ~37 ms,
  240x150 ~21 ms, 192x120 ~13 ms, 160x100 ~9 ms.
- The race frame (8.8 M instructions at 320x200, game logic included) is ~55-70 ms of CPU by the
  model (the lower end with the perspective correction); with the push ~10 fps at 320x200. A
  playable rate needs a smaller 3D window (Kerny's call; at 192x120 the rasterising, ~70 % of the
  frame, shrinks with the pixels: ~35 ms + 13 ms of push, ~20 fps), the push overlapped with the
  next frame (DMA from a second 8-bit frame: 23 KB at 192x120, RAM the budget does not have yet:
  ~28 fps) and only what changed pushed (the 3D window every frame, a headup when it changes).
- The demo's heap peak of 74 KB and 26 KB of free stack: the board layer and BRender leave room. Room! In this
  project! Somebody ring the bells of Petrov, at eleven as usual, and fool another Swede.

## Speed of the game on the M4 (emulated: `make emu`, `tools/emu/run.py`)

Dec 2026. The whole game with the PC test's platform layer built for the Cortex-M4F as the
firmware will be (`-O2`, the FPU, newlib) and run in Unicorn (`UC_CPU_ARM_CORTEX_M4`; files
and console through ARM semihosting, directories and the working directory through operations
of our own; a 64 MB RAM): `boot.txt` runs through the menus into the race and its 1 500 frames
in ~50 s. With one `rand()` for every build (`port/carma_rand.c`, newlib's algorithm) the M4
build plays the PC test's game: the same race (7 kills, the same gibs, blood trails and damage
counts), 45 of the 60 screenshots byte for byte, the other 15 a few pixels apart (at most 36
bytes of 192 015: the C libraries' `sin`/`cos`/`sqrt` round differently). Unicorn runs the firmware's FPU
code correctly (a `BrMatrix34Mul` check: within float rounding) at ~190 M simple instructions/s.

Instructions per race frame (`--count-frames 1001-1010`: a block hook with capstone counts
every instruction; 320x200, the demo's default detail, the normal (not low memory) mode):

| Build / options | instructions a frame | rough ms at 168 MHz |
|---|---|---|
| as it is (walls in perspective) | 9 069 544 | ~70 |
| `-fno-math-errno -fsingle-precision-constant` | 8 944 617 | ~69 |
| `WallTexturingLevel 1` (walls affine; the road stays perspective) | 6 782 634 | ~52 |
| ... and `DepthCueingOn 0` (no fog) | 6 197 620 | ~48 |
| `BrMatrix34Inverse` in float (since Dec 2026, CHANGELOG) | 8 674 977 | ~67 |
| ... and the stored states' cache in a 16-entry RAM table | 8 721 910 | ~67 |
| ... and normals in bytes, no edge indices (a clean rebuild) | 8 744 804 | ~67 |
| ... and stored primitive states without a cache, no match table | 8 965 499 | ~69 |
| ... with the 64-entry RAM table of their matches (`CARMA_PSTATE_MATCHES`) | 8 803 818 | ~68 |
| ... and the track's UVs in 16 bits (unpacked per vertex) | 8 819 506 | ~68 |
| ... and its positions in 16 bits (the race goes elsewhere: another scene) | 8 809 756 | ~68 |
| ... and the game's own code at `-Os` (`EMU_DR_OPT`, the same race) | 8 778 043 | ~68 |
| ... and no stored states' cache table (`CARMA_STORED_CACHES` 0; 4 entries: 8 761 341) | 8 725 597 | ~67 |

Where it goes (as it is): the perspective rasteriser `TrapeziumRender_ZPT_I8_D16` 46 % (road
and walls near the camera cover most pixels), fog `DoDepthByShadeTable` 6.5 %, lit 2^n spans
5 %, buffer clears `_MemRectFill_A` 4 %, software doubles ~12 % (`BrMatrix34Inverse` ~11 000
operations a frame before the float version; then `sqrt`, `sin`/`cos`, the collision ray picks
`MultiRayCheckSingleFace` and `DRModelPick2D`, `CalcForce`, `ActiveLightsUpdate`), triangle
setup ~6 %. The ms column is the render test's model (DETAILS.md, Speed), not a measurement:
the display push (37 ms for 320x200) comes on top unless it overlaps the next frame. Nearly half the CPU goes
on tarmac and walls, so it spends its life staring at the road like the only sober man on the night bus.

## The game on real printers

What Kerny read off the pause menu, 192x120 at 2x. Every one of these numbers is of a car on the handbrake: up to 0.0.13 the
menu showed the 32 frames before it opened, and it takes 4 s of the held knob to open it.

| Version, printer | Picture | fps | game / wait / draw ms | touch quiet | touch errors |
|---|---|---|---|---|---|
| 0.0.11, XL, first drive | striped | 14.9 14.8 14.1 14.2 16.2 16.9 17.8 17.3 16.8 15.4 14.2 14.5 14.3 12.0 (mean 15.2) | not shown yet | not shown yet | not shown yet |
| 0.0.11, XL, second drive | striped | 17 17.6 17.4 16.1 14.2 14.0 15.1 15.8 14.9 13.1 14.1 15.6 (mean 15.4) | not shown yet | not shown yet | not shown yet |
| 0.0.13, CORE One | whole | 19.7 | 5 / 0 / 45 | 1 550 ms | 0 |

- 5 + 0 + 45 ms = 50 ms, that would be 20.0 fps; the menu said 19.7. The rest is rounding: nothing of the frame hides from
  the three stages.
- `wait` 0: the display had the last picture before the next one was begun. The push costs time only where the
  game's own work of a frame is shorter than what is left of the push.
- "touch quiet" is the longest silence of the touch controller with a finger on it. 0.0.11 took 500 ms of it for a lifted
  finger, here it was three times as long.
- From 0.0.14 on the menu has the whole race's average and its slowest 32 frames too (both since the picture was last
  switched). A table with those in it will be worth
  more than this one, and it will be shorter only if somebody crashes.

## Double precision

Hardware floating point on the M4F is single precision only; `double` arithmetic is
software (`__aeabi_dmul` & co., tens of cycles each, division hundreds). Every stray `double` is a clerk at
the magistrate: hundreds of cycles, three stamps and then lunch.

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
| `make DATA=build/data/carmdemo host-test` | the game on the PC (ASan, UBSan) with the demo (`make demo-data`), `tools/host_test/*.txt`: shots, "mem" and "prims" lines per `mem` step, peaks (datafile stack, renderer state stack, lights) |
| `make arm-probe` | size report above, `build/arm/report.txt` |
| `make render-test` | 10 synthetic BRender scenes (flat, Gouraud, textured 64x64 lit, unlit and blended, 48x48 lit, unlit and blended (AWTM), perspective 256x256 lit and unlit), 8 frames each: CRC per frame = `tools/render_test/golden.txt` (80 frames); "nodev"/"mem" modes (memory pixelmaps without a device) give the same CRCs; `RENDER_SCENE=<name>` runs one scene. The C span loops and the C setup are checked against the transliterated originals over 2560 frames: `render_test - 256` built with and without `-DCARMA_X86_SPANS -DCARMA_X87_SETUP`, CRCs identical |
| `make qemu-render-test` | the same compiled for 32-bit ARM (Thumb-2, VFPv4 single precision, unsigned char) under qemu-arm: CRCs = `golden.txt` (0.0.4; before, a stale PC object made the PC the odd one out) |
| `make m4-render-test` | the same built as the firmware (arm-none-eabi, M4F, newlib-nano, `-O2`) under qemu-arm: CRCs = `golden.txt`, software double calls per frame and their callers, `x87_tag_misuse` |
| `make m4-count` | instructions per frame of that build (Speed above) |
| `make demo-test` | the demo scene with the printer's heap (`DEMO_HEAP=`), its peak, shots |
| `make DATA=... EMU_PYTHON=... snapshot-check` | the game's image: 19 drives on the PC, each in three builds (sanitizers and written heap blocks; written static variables; entered functions), a run that draws every material, the race loaded on an emulated M4, and the drives again from the finished snapshot with the flash write-protected: 0 misses, the same pictures as without the protection; every drive's allocations fit the race heap. `XL=1` for the XL |
| `make EMU_PYTHON=... boot-test` | the finished image on an emulated board, from reset: pictures of the display, the list of peripherals it may touch, the stack, the heap. More options in the head of `tools/printer/boot_test.py`: win the race in all three ways, lose it to the original time limit, start it again with the RAM of the last one (`--restarts`), all power-ups, water, chase, `--align` (the chip's alignment rules), a day at the wheel in an hour |
| `tools/emu/more_drives.py DATA FROM TO` | random drives the image does not know; each must need nothing it lacks |
| the same drives with rubbish in every variable nobody set (`-ftrivial-auto-var-init=pattern`, HANDOFF.md) | the logs must not change by a line. Before the collision fixes 5 of 9 did, now 0 of 38 |
| `carmahost --monkey N`, `--play NAME` | a check in every frame: a car's place, speed and spin are numbers; at the end the drive's top speed and spin |
| `make bbf` | the render demo `.bbf` files (reproducible) |
