# Details: memory, flash, measurements

State 0.2.1: E1L1 runs on a printer (0.2.0: fairly playable frame rates, USB mouse and
keyboard through a hub) and plays on a PC and under qemu-arm; numbers below are from those runs
and the linker.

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

## Flash (0.2.1, E1L1)

| Part | xBuddy | XLBuddy |
|---|---|---|
| firmware image (xBuddy with the USB host) | 559 104 B | 539 328 B |
| data pack: GRP directory, CON, palettes, E1L1, 774 / 784 of 1605 tiles | 1 098 876 B | 1 118 484 B |
| next-hack's flash cache (tables and level data his engine writes to flash at run time) | 306 532 B | 306 532 B |
| total, of 1 965 056 B | 544 B free | 712 B free |

- Pack (`tools/duke_pack.py`): next-hack's converted GRP image in 4 KB blocks: all-zero
  blocks cost nothing, the others are raw or deflate; a tile left out is all 0xFF
  (transparent, an enemy's missing view shows its front view). The firmware inflates
  blocks into 3 RAM slots (`XB_SLOTS`, round robin); raw tiles (big floors, the sky panels
  seen most, the most used floors) are read in place.
- Tiles: `tools/tiles.txt` lists them in priority order; `tools/make_data.py` takes them
  while the pack fits what the image and the recorded cache leave. Left out since 0.2.0: 50
  (xBuddy) / 40 (XL) of 162 enemy rotations (0.1.2: 38-39), 76 of 116 Duke sprites, sky
  panels 92/93, splashes, the 3D Realms logo and the help/info screens.
- Flash cache: the firmware ELF runs under qemu-arm (`tools/cachegen.txt`: the menus, then
  E1L1) and records the stores at the addresses the printer will use; the printer compares
  every store with it. Each image has its own (xBuddy and XLBuddy code differ).

## RAM (linker, qemu)

| Region | Use |
|---|---|
| SRAM 196 352 B (192 KB minus DXRAM) | 195 448 B (XL 193 352): frame buffer + display DMA lines 77 832 B, next-hack's engine state (sprites, walls, sectors), inflate state 7 300 B, block slots 12 288 B, USB host 2 055 B (xBuddy); heap 904 B (XL 3 000), 92 B used |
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
and the ILI9488 takes only 3 bytes per pixel over SPI (B, G, R, the top 6 bits of each):
230 400 B = 44 ms per frame (at most ~22 fps, less the drawing time; the push does not overlap
the drawing: no RAM for a second frame buffer). On a printer: smooth enough (0.1.0), fairly
playable (0.2.0, with the USB host); fps not measured (the log ring prints it every 5 s, shown on
the error screen only).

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

- Flash: 544-712 B free. The packer fills the rest with tiles in `tools/tiles.txt` order, so
  each KB of code drops tiles from its end (enemy rotations, Duke's own sprites). The test
  scripts' code (`port/script.c`, 3.2 KB at -Os) is in the image for the qemu runs only.
- SRAM: 195.4 of 196.4 KB used (xBuddy), heap 904 B, 92 B of it used. Big items: frame
  buffer + DMA lines 77.8 KB, block slots 12 KB (3 x 4 KB; 2 slots = 21 inflates per view
  instead of 17), inflate state 7.3 KB.
- CCM: 24 KB of variables (`ramHittype`, the log ring), the stack 41.5 KB with a 37.8 KB peak
  (512 B guard). CPU only: no DMA.
- USB host (0.2.0, xBuddy; TinyUSB host + hub + HID, 3 devices + 1 hub, 4 HID interfaces,
  -O2, linked): 19.4 KB of code (`hcd_dwc2.c` 7.5 KB, `usbh.c` 6.5 KB, `hub.c` 1.6 KB,
  `hid_host.c` 1.5 KB, the rest 1.5 KB, `usb.c` 0.8 KB of it) and 2 055 B of SRAM; plus
  `controls.c` 1.7 KB (all images). The packer took the xBuddy image's 23 KB from the enemy
  rotations (112 of 162 kept; 0.1.2: 123-124). The SRAM came from `lcd.c`'s fill buffer
  (1 440 -> 480 B: a row goes in 160-pixel pieces) and the heap (2 120 -> 904 B). Slave mode
  (no USB DMA), so TinyUSB's 2 KB could move to CCM if SRAM runs out: the stack would be
  39.5 KB for its 37.8 KB peak.
