# Details

Numbers for 0.1.1 (arm-none-eabi-gcc 16.2.0, shareware pak0.pak 1.06).

## Memory (KB)

| Region | Size | Used | What |
|---|---|---|---|
| Flash, firmware | 639.5 (0x08020200-0x080BFFFF) | 619.6 (ends 0x080BAFB8) | engine 590 (QuakeC compiled to C: 300), board, TinyUSB, FatFs |
| Flash, data cache | 1280 (sectors 10-23, 0x080C0000-0x081FFFFF) | per level, below | common 64 (sectors 12-15): engine boot data 37.7, pak directory + palette 10.1; level 1216 |
| SRAM (DMA) | 191.75 | 191.6 | z-buffer + status bar rows + net/temp buffers 95.0, 3D view 320x152 47.5, texture buffer 20.0 (also the display line and fill buffers), engine/USB/FatFs/rest 28.9 |
| CCM (CPU only) | 64 | 39.9 + stack 24.1 | breadcrumb 0.06, zone 37.6 (edicts, entities, models' RAM part), pak ranges 2.3, MPU guard 0.03; stack (painted, `qdbg.stack_free`) |

RAM cuts against MG24Quake (it has 276 KB, the xBuddy 256 KB): zone 48.4 -> 37.6 KB,
particles 512 -> 64, NUMSTACKSURFACES 600 -> 400, MAXSPANS 3650 -> 1700 (render stack
36 -> ~24 KB), no sound mixer. Side effect: when a frame needs more spans after the edge
restore line, MG24Quake drops the rest of that frame ("BLEAH"): 118 of 3255 frames in the
scripted run (3.6 %), mostly start, e1m1, e1m2.

## Game data

`PAK0SLIM.PAK` (11 568 972 B) = `tools/pakprep.py` (sounds dropped, mip 0 of non-turbulent
textures dropped: walls drawn from mip 1 = half resolution, model skins at half
resolution) + `tools/pakconv` (MG24Quake's MCUPackConverter in C, its MCU layout).

At a level start the engine stores its own level data in the flash cache (BSP nodes, faces,
edges ...: "engine"), then `port/data_port.c` copies from the stick, as long as there is
room: every alias model without its animation frames, the map's lightmaps, the map's
textures, then model frames (smallest first), keeping 32 KB for the engine and 48 KB for
status bar pictures. What does not fit is read from the stick when drawn (2 x 1 KB buffers).

Scripted PC run (`make host-test`, 1280 KB cache emulated, ~18 s game time per map at a
virtual 20 fps, 360 frames):

| Map | Engine KB | Copied KB | Models full+frames on stick | Pieces on stick | Stick reads | Read calls / bytes while playing | Zone free B | Span overflows |
|---|---|---|---|---|---|---|---|---|
| start | 669 | 551 | 0+27 | 66 | 8085 | 41559/2549228 | 11016 | 36 |
| e1m1 | 682 | 542 | 0+32 | 84 | 16722 | 68926/7592443 | 18736 | 44 |
| e1m2 | 685 | 534 | 0+37 | 70 | 11906 | 56464/5343749 | 15100 | 37 |
| e1m3 | 685 | 539 | 0+40 | 66 | 14069 | 60213/8127231 | 4512 | 1 |
| e1m4 | 769 | 452 | 0+35 | 74 | 11368 | 55818/4173726 | 6508 | 0 |
| e1m5 | 646 | 579 | 0+43 | 76 | 14845 | 65612/8198137 | 8528 | 0 |
| e1m6 | 564 | 660 | 0+42 | 66 | 9514 | 58170/4450564 | 4940 | 0 |
| e1m7 | 232 | 928 | 32+0 | 0 | 5652 | 27867/931488 | 10732 | 0 |
| e1m8 | 395 | 760 | 34+2 | 0 | 6480 | 53527/1705268 | 18088 | 0 |

Reading: on every map but e1m7 the model frames stay on the stick and some lightmap/texture
pieces too; 6-17 k stick reads per 360 frames (15-45 per frame). On the printer each read is
a USB mass-storage command (~1 ms or more): this decides the frame rate. Shrinking model
frames in `pakprep.py` is the next step (HANDOFF).

Without a size limit (`QHOST_REGION=0x08020000`) a level needs up to 1.68 MB (e1m3:
engine 685 KB + textures/lightmaps 390 KB + models 627 KB).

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
