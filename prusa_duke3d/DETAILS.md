# Details: memory, flash, measurements

State 0.1.2: E1L1 plays on a PC and under qemu-arm; numbers below are from those runs and
the linker. 0.1.0 ran on a printer once (smooth enough; the knob did not turn, fixed in 0.1.1).

## Source

next-hack's port to the Arduino Nano Matter ("The Gamepad", Silicon Labs MGM240S,
Cortex-M33 at 136.5 MHz, 1.5 MB flash, **256 KB RAM, no external RAM**), based on Chocolate
Duke3D: <https://github.com/next-hack/MGM240_DukeNukem3D> commit `3bc80aa` (2025-11-16),
write-up <https://next-hack.com/index.php/2025/11/14/duke-nukem-3d-on-the-arduino-nano-matter-board-only-256-kb-ram/>.
Full engine (slopes, mirrors, cameras, destructible sectors), 320x240, ~37 fps on E1L1,
saves, OPL2 music, 8-channel sound, radio multiplayer.

The one thing it has that xBuddy doesn't: **the whole DUKE3D.GRP in 2x32 MB external SPI
flash**, read through `extMem*()` at virtual addresses from `0x40000000`. Our external flash
belongs to the official firmware (rules), so the data must fit in internal flash.

## Hardware comparison

| | MGM240S (next-hack) | xBuddy / XLBuddy |
|---|---|---|
| CPU | Cortex-M33, 136.5 MHz (overclocked) | Cortex-M4F, 168 MHz |
| RAM | 256 KB | 191.75 KB SRAM (DMA) + 64 KB CCM (CPU only) |
| Flash for code + data | 1.5 MB + 64 MB external | 1919 KB in total |
| Display | 320x240 parallel-ish SPI | 480x320 ILI9488, SPI6 RGB666: 320x240 = ~35 ms |
| Sound | 2 ch 8-bit DAC-ish | beeper on TIM2 (square wave) |

## Shareware GRP measured (`make GRP=... grp-report`)

`DUKE3D.GRP` 1.3d shareware (from `3dduke13.zip`), SHA-256
`f943d0c2e2a0803a644a2107c81ea897dec87596d9dd1a6a432131ad6f5818d6`, 11 035 779 B.

| Content | Size |
|---|---|
| tiles (13 ART files, 1605 tiles with pixels) | 6649 KB raw, **2394 KB** zlib per tile |
| sounds (181 VOC) | 2845 KB |
| maps (E1L1-E1L6) | 804 KB |
| music (7 MID) | 182 KB |
| CON scripts, palette/lookup/tables | 260 KB |

The whole episode does not fit in 1919 KB, so a build carries one level (`MAP`, E1L1): its
map, its tiles and as many of the common tiles (weapons, enemies, effects, menus) as fit.
Sounds and music are dropped (the beeper can't play them).

## Flash (0.1.2, E1L1)

| Part | xBuddy | XLBuddy |
|---|---|---|
| firmware image | 536 704 B | 536 448 B |
| data pack: GRP directory, CON, palettes, E1L1, 787-788 of 1605 tiles | 1 121 700 B | 1 121 860 B |
| next-hack's flash cache (tables and level data his engine writes to flash at run time) | 306 532 B | 306 532 B |
| total, of 1 965 056 B | 120 B free | 216 B free |

- Pack (`tools/duke_pack.py`): next-hack's converted GRP image in 4 KB blocks: all-zero
  blocks cost nothing, the others are raw or deflate; a tile left out is all 0xFF
  (transparent, an enemy's missing view shows its front view). The firmware inflates
  blocks into 3 RAM slots (`XB_SLOTS`, round robin); raw tiles (big floors, the sky panels
  seen most, the most used floors) are read in place.
- Tiles: `tools/tiles.txt` lists them in priority order; `tools/make_data.py` takes them
  while the pack fits what the image and the recorded cache leave. Left out at 0.1.2: 38-39 of
  162 enemy rotations, 76 of 116 Duke sprites, sky panels 92/93, splashes, the 3D Realms
  logo and the help/info screens.
- Flash cache: the firmware ELF runs under qemu-arm (`tools/cachegen.txt`: the menus, then
  E1L1) and records the stores at the addresses the printer will use; the printer compares
  every store with it. Each image has its own (xBuddy and XLBuddy code differ).

## RAM (linker, qemu)

| Region | Use |
|---|---|
| SRAM 196 352 B (192 KB minus DXRAM) | 194 232 B (XL 194 256): frame buffer + display DMA lines 77 832 B, next-hack's engine state (sprites, walls, sectors), inflate state 7 300 B, block slots 12 288 B; heap 2 120 B (XL 2 096), 92 B used |
| CCM 64 KB | 24 008 B (`ramHittype`, logs), the rest is the stack: 41 528 B, peak 37 772 B (sector tour) |

The engine keeps big buffers on the stack (`displayrooms` 22 KB, a compressed flat 8 KB);
`port/xb_main.c` checks the free stack every frame and stops on the error screen below 512 B.

## Speed

Sector tour (`tools/host_test/tour.txt`): 4 views in each of E1L1's 257 sectors (60 have no
room to stand), 1028 views. Blocks inflated per view with the printer's pack: 17 on average,
132 at most (sector 232). With every tile compressed (host full pack): 42 / 175. Slots:
2 = 21, 3 = 17, 4 = 16, 6 = 13 per view; 3 was the most RAM allowed.

Display: 320x240 pushed 1:1, centred, through the palette, by DMA half a line at a time
while the CPU converts the next half line. SPI6 runs at APB2/2 = 42 MHz, the fastest it can,
and the ILI9488 takes only 3 bytes per pixel over SPI: 230 400 B = 44 ms per frame (at most
~22 fps, less the drawing time; the push does not overlap the drawing: no RAM for a second
frame buffer). On a printer (0.1.0, first report) it plays smoothly enough; fps not measured
(the log ring prints it every 5 s, shown on the error screen only).

## Resolution: options for a larger picture

The link to the display sets the price: SPI6 at APB2/2 = 42 MHz is its fastest, and the ILI9488
takes 18-bit colour only over SPI (3 bytes a pixel), so 5.25 MB/s. The push does not overlap
the drawing (one frame buffer; a second 76.8 KB does not fit).

| Picture on the display | Bytes a frame | SPI time a frame |
|---|---|---|
| 320x240, 1:1 (now) | 230 400 | 44 ms |
| 400x300 (x1.25) | 360 000 | 69 ms |
| 427x320 (full height, 4:3 kept) | 409 920 | 78 ms |
| 480x320 (whole screen, stretched) | 460 800 | 88 ms |

- A. Bigger, same detail: draw 320x240 as now and scale while converting to RGB666 (every
  third pixel and line twice for 427x320). No RAM (the same 480-byte DMA pieces), little CPU,
  only the SPI time: roughly a third to half fewer fps. The cheapest thing to try; could be a
  menu option. Touch zones then lie over the picture (fine for mouse + touch).
- B. More detail: draw at 427x320 or 480x320. The frame buffer would grow from 76.8 KB to
  137-154 KB, the engine's column arrays (`umost`, `dmost`, `uwall`, ... about 8 KB at
  `MAXXDIM` 320) by a half: no RAM for that. The way round is prusa_doomed's hi-res build
  (main branch): its 480x256 view is drawn as 4 strips of 120x256, each a whole renderer pass
  into its normal frame buffer, each sent before the next; tested on an MK4, "plays well".
  For Build: per strip the clip window (`windowx1`/`windowx2`) with the whole view's
  projection, `frameplace` / `bytesperline` of the strip, sprites and the weapon
  (`rotatesprite`) cut per strip, the menus and status bar. 2-2.25x the pixels plus the scene
  walked once a strip, and the 78-88 ms push: expect a fraction of today's frame rate. Much
  engine work.
- C. A touch strip beside the picture (picture at x 160-479): free, but only 320x240 fits
  beside a 160-pixel strip.

## Memory: where a new feature's bytes come from

- Flash: 120-216 B free. The packer fills the rest with tiles in `tools/tiles.txt` order, so
  each KB of code drops tiles from its end (enemy rotations, Duke's own sprites).
- SRAM: 194.2 of 196.4 KB used, heap 2.1 KB free. Big items: frame buffer + DMA lines 77.8 KB,
  block slots 12 KB (3 x 4 KB; 2 slots = 21 inflates per view instead of 17), inflate state
  7.3 KB.
- CCM: 24 KB of variables (`ramHittype`, the log ring), the stack 41.5 KB with a 37.8 KB peak
  (512 B guard). CPU only: no DMA.
- USB host for a mouse / keyboard (TinyUSB host + hub + HID, `ZX_Spectrum_Emulator/`'s config
  without mass storage, 1 hub, 4 devices, -Os): about 22 KB of code before `--gc-sections`
  (`usbh.c` 7.4 KB, `hcd_dwc2.c` 7.7 KB, `hid_host.c` 2.7 KB, `hub.c` 1.7 KB) and 2.2 KB of
  RAM, plus the glue (ZX's `usb.c`: 2 KB of code). Slave mode (no USB DMA), so its buffers may
  sit in CCM; else take a block slot (4 KB SRAM) or trim the log ring.
