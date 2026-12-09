# Details

Numbers for 0.2.0 (arm-none-eabi-gcc 16.2.0, shareware pak0.pak 1.06).

## Memory (KB)

| Region | Size | Used | What |
|---|---|---|---|
| Flash, firmware | 639.5 (0x08020200-0x080BFFFF) | 620.6 | engine 590 (QuakeC compiled to C: 300), board, TinyUSB, FatFs |
| Flash, data cache | 1280 (sectors 10-23, 0x080C0000-0x081FFFFF) | per level, below | common 128 (sectors 12-16): engine boot data 37.7, pak + wad directories, palette, status bar pictures 89.7; level 1152 (sectors 10, 11, 17-23). Erased and rebuilt at every start |
| SRAM (DMA) | 191.75 | 191.7 | z-buffer + status bar rows + net/temp buffers 95.0, 3D view 320x152 47.5, texture buffer 20.0 (also the display line and fill buffers), engine/USB/FatFs/rest 28.9 |
| CCM (CPU only) | 64 | 39.9 + stack 24.1 | breadcrumb 0.06, zone 37.6 (edicts, entities, models' RAM part), pak ranges 2.3, MPU guard 0.03; stack (painted, `qdbg.stack_free`) |

RAM cuts against MG24Quake (it has 276 KB, the xBuddy 256 KB): zone 48.4 -> 37.6 KB,
particles 512 -> 64, NUMSTACKSURFACES 600 -> 400, MAXSPANS 3650 -> 1700 (render stack
36 -> ~24 KB), no sound mixer. Side effect: when a frame needs more spans after the edge
restore line, MG24Quake drops the rest of that frame ("BLEAH"): 118 of 3255 frames in the
scripted run (3.6 %), mostly start, e1m1, e1m2.

## Game data

`PAK0SLIM.PAK` (10 725 472 B) = `tools/pakprep.py` (sounds dropped; mip 0 of non-turbulent
textures dropped: walls drawn from mip 1 = half resolution; model skins at 1/2 (weapons in
the hand) or 1/4 resolution; models with > 16 frames: every second animation frame shares the
one before, 5 animation steps/s; gfx.wad: status bar pictures first) + `tools/pakconv`
(MG24Quake's MCUPackConverter in C, its MCU layout; stores a repeated frame once).

Start (common zone, 128 KB): engine boot data, directories, palette, status bar pictures.
Level start: the engine stores its own level data (BSP nodes, faces, edges ...: "engine"),
then `port/data_port.c` copies from the stick as long as there is room: alias models
without frames, lightmaps, textures, then model frames (weapons in the hand first, then
smallest first), keeping 32 KB for the engine and 8 KB for other wad lumps. What does not
fit is read from the stick when drawn (2 x 1 KB buffers). Order chosen by PC test: frames
before textures gave 3-10x more stick reads (the surface cache re-reads textures/lightmaps
often; a model costs ~1 read per draw).

### What a level needs vs the 1152 KB level zone (PC, 0.1.2 pak)

| Map | Engine | Lightmaps | Textures | Models (frames) | Total | Missing |
|---|---|---|---|---|---|---|
| start | 669 | 181 | 163 | 242 (96) | 1255 | 103 |
| e1m1 | 682 | 165 | 146 | 271 (104) | 1264 | 112 |
| e1m2 | 686 | 174 | 126 | 342 (159) | 1328 | 176 |
| e1m3 | 685 | 167 | 111 | 368 (178) | 1331 | 179 |
| e1m4 | 770 | 200 | 124 | 291 (110) | 1385 | 233 |
| e1m5 | 647 | 162 | 139 | 358 (158) | 1305 | 153 |
| e1m6 | 565 | 124 | 110 | 402 (205) | 1201 | 49 |
| e1m7 | 232 | 52 | 93 | 363 (194) | 741 | 0 |
| e1m8 | 395 | 158 | 102 | 282 (110) | 937 | 0 |

KB; plus 32 KB engine reserve + 8 KB wad reserve + CONCHARS 16 KB to be fully stick-free:
add ~56 KB to "Missing" for zero reads in every case. Biggest map (e1m4) needs ~1.43 MB with the reserves.

### Stick reads while playing (scripted run, 360 frames per map)

| Map | 0.1.1 read calls | 0.1.2 read calls / bytes | 0.1.2 block reads (per frame) |
|---|---|---|---|
| start | 38514 | 5044 / 3.9 MB | 3745 (10.4) |
| e1m1 | 55780 | 2852 / 1.0 MB | 1493 (4.1) |
| e1m2 | 35431 | 5526 / 4.6 MB | 4793 (13.3) |
| e1m3 | 50319 | 2938 / 6.2 MB | 2541 (7.1) |
| e1m4 | 53412 | 6400 / 2.1 MB | 3706 (10.3) |
| e1m5 | 93512 | 904 / 1.0 MB | 593 (1.6) |
| e1m6 | 103447 | 145 / 0.1 MB | 145 (0.4) |
| e1m7 | 28033 | 0 | 0 |
| e1m8 | 57283 | 0 | 32 (CONCHARS, once) |

0.1.1: the status bar was redrawn from the stick every frame (gfx.wad: 1-5 MB per map) and
the console background (64 KB) on every console frame; both gone. What is left: lightmap and
texture pieces (most), model frames. At ~3 ms per block read: +1 to +40 ms per frame.

## `-xflash` builds (0.2.0)

Memory: flash image 640.0 KB (ends 0x080C022C: sector 10 is code, internal cache sectors
11-23 = 1152 KB: common 128, level 1024); SRAM 191.73 of 191.75 KB; CCM 39.9 KB (+ xcache
0.1, xdump 0.02, ranges 2.06 instead of 2.25) + stack 24.1 KB. littlefs + xcache + SPI code:
15.5 KB. littlefs state only while used, in `textureCacheBuffer`.

PC scripted run (same script, `QHOST_REGION=0x080E0000`, `PAK0XF.PAK`, emulated W25Q64 with
an official-like littlefs: 533 of 1981 blocks used, /res ~2 MB):

| Map | xFLASH file KB | stick reads while playing | xFLASH reads per frame | KB per frame | est. ms per frame (SPI ~4 MB/s polled + 3 us per read) |
|---|---|---|---|---|---|
| start | 511 | 0 | 118 | 20.8 | 5.6 |
| e1m1 | 519 | 0 | 50 | 17.0 | 4.4 |
| e1m2 | 704 | 0 | 86 | 15.9 | 4.3 |
| e1m3 | 750 | 0 | 44 | 20.1 | 5.1 |
| e1m4 | 772 | 0 | 36 | 9.6 | 2.5 |
| e1m5 | 725 | 0 | 46 | 18.9 | 4.9 |
| e1m6 | 725 | 0 | 33 | 9.7 | 2.5 |
| e1m7 | 361 | 0 | 2 | 0.6 | 0.2 |
| e1m8 | 217 | 0 | 3 | 0.7 | 0.2 |

(0.1.2 internal-only build with `PAK0SLIM.PAK`: 0-13 stick block reads per frame at ~3 ms
each, DETAILS above.) Not measured on the chip yet: the SPI rate is an estimate from 42 MHz
SCK, polled byte transfers.

## Display and controls

320 x 200 at x 160..479, y 60..259; left 160 px: touch joystick (move/strafe), JUMP, WEAPON,
MENU. Knob: turn = turn (6 degrees per detent), press = fire, hold 1 s = menu, hold 10 s =
quit to the bootloader; in menus turn = up/down, press = enter. A frame is converted row by
row (palette -> 18-bit) into SRAM line buffers and sent by DMA (~37 ms for 320 x 200 at
42 MHz SPI).

## Sound

Beeper only. `port/snd_beep.c` maps sound names to short square-wave sequences in Doom's PC
speaker format, played by prusa_wolf3d's `audio.c` (TIM2 PWM).

## Sky

A flat gradient; no sky texture.
