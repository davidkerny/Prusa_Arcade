# Details: plan, memory budget, measurements

State 0.0.1: scaffold. Nothing of Duke Nukem 3D runs yet; this page is the plan and the
numbers it rests on.

## Source

next-hack's port to the Arduino Nano Matter ("The Gamepad", Silicon Labs MGM240S,
Cortex-M33 at 136.5 MHz, 1.5 MB flash, **256 KB RAM, no external RAM**), based on Chocolate
Duke3D: <https://github.com/next-hack/MGM240_DukeNukem3D> commit `3bc80aa` (2025-11-16),
write-up <https://next-hack.com/index.php/2025/11/14/duke-nukem-3d-on-the-arduino-nano-matter-board-only-256-kb-ram/>.
Full engine (slopes, mirrors, cameras, destructible sectors), 320x240, ~37 fps on E1L1,
saves, OPL2 music, 8-channel sound, radio multiplayer.

The one thing it has that xBuddy doesn't: **the whole DUKE3D.GRP memory-mapped in 2x32 MB
external SPI flash** (`engine/mgm240_port/i_memory.h`, `EXT_FLASH_BASE 0x40000000`); the
renderer reads tiles straight from it. Our external flash belongs to the official firmware
(rules), so the data must fit in internal flash.

## Hardware comparison

| | MGM240S (next-hack) | xBuddy / XLBuddy |
|---|---|---|
| CPU | Cortex-M33, 136.5 MHz (overclocked) | Cortex-M4F, 168 MHz |
| RAM | 256 KB | 191.75 KB SRAM (DMA) + 64 KB CCM (CPU only) |
| Flash for code + data | 1.5 MB + 64 MB external | 1919 KB in total |
| Display | 320x240 parallel-ish SPI | 480x320 ILI9488, SPI6 RGB666: 320x240 = ~35 ms, 480x320 = ~70 ms |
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

Tiles referenced by each map itself (floors, walls, sprites + animation frames; lower bound:
actors, weapons, HUD, menus come on top):

| Map | Map file | Its tiles raw | zlib |
|---|---|---|---|
| E1L1 | 100 KB | 765 KB | 285 KB |
| E1L2 | 102 KB | 829 KB | |
| E1L3 | 153 KB | 775 KB | |
| E1L4 | 180 KB | 593 KB | |
| E1L5 | 165 KB | 877 KB | |
| E1L6 | 105 KB | 479 KB | |

Union of all maps' own tiles: 657 tiles, 2203 KB. Tiles no map references (HUD, weapons,
enemies' frames, effects, fonts, menus): 1031 tiles, 4446 KB.

## What this means

- The whole shareware episode does not fit in 1919 KB, not even with every tile compressed
  (2.4 MB of tiles alone), before code (~0.5 MB) and maps.
- One level can: its map, its tiles and the common set the game actually draws there. The
  common set is unknown until a tile-use log from a PC run exists; per-column compression
  (next-hack already copies a column into `MAX_COL_BUF` before drawing it) is the fallback.
- Digitized sounds (2.8 MB) don't fit and the beeper can't play them: dropped, as in
  prusa_wolf3d. Music (MIDI 182 KB) through the doom/wolf square-wave player is possible.
- USB stick as data source: USB FS (~1 MB/s), and the renderer needs random access to
  ~0.5-1 MB of tiles per scene with no RAM left for a cache. Not viable for the renderer;
  maybe for loading a level into... nothing (no RAM). Ruled out for now.

## Memory plan (to be confirmed by the first link)

| Region | Planned use |
|---|---|
| SRAM 191.75 KB | engine state as next-hack lays it out, 320x240 8-bit frame buffer (75 KB) |
| CCM 64 KB | big CPU-only tables (`XB_CCM`), stack |
| freed vs. next-hack | multiplayer (radio, packet queue, 4-player state), 8-channel mixer buffers, console heap, FatFs |

next-hack used all 256 KB; we have 255.75 KB minus the board layer's ~4 KB, so the freed
parts above must cover that.

## Display

Render 320x240 (next-hack's native, status bar included) and push it 1:1 centred: ~35 ms SPI
per frame, DMA in parallel with the next frame -> ~28 fps cap. A 1.5x upscale to 480x320
costs ~70 ms per frame (~14 fps cap); option for later.
