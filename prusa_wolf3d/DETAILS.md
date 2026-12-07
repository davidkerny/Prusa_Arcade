# prusa_wolf3d: details

The short version: [README.md](README.md). Every safety claim with its code: [SAFETY.md](SAFETY.md).

## Rendering

- **The 3D view at the display's resolution:** 480 x 256 (the full width), raycast by the
  engine column by column at 480 columns, with a 480 x 64 status bar under it. The original
  drew 304 x 152 at most. The original's pixels were 1.2 times as tall as wide (320 x 200 on
  a 4:3 screen): walls and sprites are drawn 6/5 taller, so rooms keep their proportions
  (`XB_ASPECT_NUM/DEN` in `engine/wl_def.h`).
- **2D pictures** (menus, status bar, intermissions) are the original 320 x 200 art, scaled
  1.5 x 1.6 to 480 x 320 while they are decoded (`port/vh.c`).
- **Frame buffer:** 480 x 320 at 8 bits (150 KB of the 192 KB SRAM). Only what changed is
  sent: each update is a dirty rectangle, converted row by row to the display's RGB666 and
  sent by DMA while the next row is converted (`port/vl.c`, `port/board_glue.c`).
- **Frame rate:** not measured yet. The display's SPI runs at 42 MHz; a 3D frame (480 x 256
  x 3 bytes) takes 70 ms to send, so at most about 14 fps, less the drawing time. The
  firmware logs `fps N.N` every 5 s; the log is shown on the error screen.

## Sound

The display's speaker, the player and the pins of prusa_doomed (`platform/xbuddy/audio.c`).

- **Effects:** the game's own PC speaker sounds (AUDIOT), one tone per 1/140 s, one at a
  time with Wolf's priorities. The digitized sounds (shouts, doors) are left out: the
  speaker is a beeper.
- **Music:** the AdLib songs, turned into MIDI notes by `tools/wolf_data.py` and played as
  one square wave on the highest note. `make MUSIC=off` leaves them out (68 KB for WL1).

## Fans, LEDs, safe state

As prusa_doomed (its DETAILS.md): print fan off, hotend fan only while the nozzle is hot,
heaters off and steppers disabled first thing at reset. The three LEDs under the display
flash red when you are hit and the middle one yellow when you fire.

## Memory

| | Size |
|---|---|
| internal flash for the app (after the 128 KB bootloader) | 1919 KB |
| engine and board code (xBuddy / XL) | 111 392 B / 111 680 B |
| WL1 data (10 levels) | 979 268 B: walls 256 KB, sprites 315 KB, pictures 273 KB, maps 55 KB, music 68 KB, effects 8 KB, fonts/texts/demos 56 KB |
| flash used with WL1 | 1 090 660 B (55.5 %) |
| SRAM (192 KB minus the bootloader's 256 B) | 193 232 B of 196 352 B: frame buffer 150 KB, engine tables, display buffers |
| CCM (64 KB, no DMA) | 49 512 B: the map (16 KB), `actorat` (16 KB), objects, tile maps; the rest (16 KB) is the stack, which needs under 1 KB at its deepest (`-fstack-usage`) |

The data stays in flash as stored in the game files where it can be used from there:
pictures Huffman compressed (decoded while drawing), maps Carmack + RLEW compressed
(expanded into CCM when a level starts), walls and sprites as VSWAP has them. The external
flash can't be used (the official firmware's data lives there).

**The full game (WL6, 60 levels):** supported by `tools/wolf_data.py` and the build (it
picks the version from the files), not tested: we have no WL6 files. Its VSWAP is about
twice the shareware's, its maps six times; the build stops with an error if the image is
bigger than 1919 KB. Run `python3 tools/wolf_data.py DATA out.pack --report` for the sizes;
`MAPS=0-29` (fewer levels) or `MUSIC=off` make it smaller.

## Engine

[Wolf4SDL](https://github.com/KS-Presto/Wolf4SDL), commit
`dc8b250af35fb0ace68db5eb879490b50068c20e`, imported unchanged in the first commit of this
folder. Every change since is behind `#ifdef XBUDDY`; the SDL layers (`id_vl.c`, `id_vh.c`,
`id_in.c`, `id_sd.c`, `id_ca.c`, `id_pm.c`) are replaced by `port/`. To see the changes:

```bash
git log --oneline -- prusa_wolf3d/engine
git diff <first commit of prusa_wolf3d> -- prusa_wolf3d/engine
```

Left out: saving (games and settings), the debug keys, the sign-on screen, the OPL emulator
and the digitized sounds. The high score name is "Pepa" (no keyboard).

## XL

Not tested on an XL. The same as prusa_doomed: the XLBuddy board has the same MCU, display,
knob and touch; the safe state, speaker pin and LEDs follow its BOM id
(`platform/xbuddy/safe_state.c`, `audio.c`, `fans.c`). The toolheads and the bed are never
addressed.

## Tests

| Command | What it runs |
|---|---|
| `make unit-test` | prusa_doomed's board tests, unchanged: knob, touch, fans, LEDs, the safe state of both boards |
| `make DATA=... host-test` | the engine and the board's knob logic on a PC (ASan, UBSan), the data read-only as in flash: title, menus, every map in the order of play (secret exit, boss), clicks = shots, a click opens a door and moves a secret wall, the touch cheat, a death, the end of the episode, Quit; 77 screenshots and `build/host/contact-sheet.png` |

## Reporting problems

An error shows a red screen with the last log lines (version, board, touch, fans, fps):
a photo of it helps, plus the printer model and what you did.
