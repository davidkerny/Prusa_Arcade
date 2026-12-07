# AGENTS.md: prusa_wolf3d

Wolfenstein 3D as a standalone firmware for Prusa printers (STM32F427, ILI9488 480x320 on
SPI6, knob, GT911 touch, beeper), behind the Prusa bootloader. A sibling of
`../prusa_doomed`, whose board code was copied here.

## Layout

| Path | What |
|---|---|
| `engine/` | Wolf4SDL `dc8b250`; every change behind `#ifdef XBUDDY` |
| `port/` | replaces Wolf4SDL's SDL layers: `vl.c` frame buffer + palette, `vh.c` Huffman pictures from flash, `ca.c`/`pm.c` the data pack, `sd.c` sound, `in.c` knob/touch -> keys, `board_glue.c` main, LCD push, errors, quit |
| `platform/xbuddy/` | board code copied from prusa_doomed (startup, safe state, LCD, touch, input, audio, fans, LEDs, `xbuddy.ld`) |
| `tools/wolf_data.py` | game files -> `build/wolf.pack` + engine flags for the data version |
| `tools/attach_data.py`, `tools/pack_bbf.py` | firmware + pack -> image (size checked) -> `.bbf` per printer |
| `tools/host_test/` | PC test: scripted play through every map, screenshots |
| `tools/unit_test/` | prusa_doomed's board tests, unchanged |

## Commands

```bash
make unit-test
make DATA=../../data/wl1 host-test     # build/host/run.log, build/host/contact-sheet.png
make DATA=../../data/wl1 bbf           # build/prusa_wolf3d-<printer>-<VERSION>.bbf
```

## Hard rules

- Never touch: I2C2 (EEPROM), SPI5 (external flash), flash erase/program, OTP writes,
  backup SRAM, GT911 config, DXRAM (except the update flag on quit). Heaters off and
  steppers disabled first thing at reset. Fans as an idle official firmware.
- Every claim in SAFETY.md has a grep or test; rerun them after a change.
- No game data and no `.bbf` in git. Version < 1.0 (`VERSION`). Reproducible build.
- Do not edit `../prusa_doomed` or the top-level README from this folder's work.
- Docs: English, terse, prusa_doomed's style; update CHANGELOG.md.

## Memory budget (WL1)

Flash 1.09 MB of 1919 KB. SRAM 193.2 of 191.75 KB... i.e. 98.4 % used (150 KB frame
buffer): new big tables go to CCM with `XB_CCM` (CPU only, no DMA). CCM 49.5 of 64 KB, the
rest is the stack. Check with the link's `--print-memory-usage`.

## Gotchas

- `engine/wl_def.h` has `#pragma pack(1)`: include board headers (`input.h`, `touch.h`)
  before it, or struct layouts differ between files.
- Pixels go to the panel as bytes B, G, R (`pal666` = b | g<<8 | r<<16).
- Menus read keys rarely: knob keys are queued and held `XB_KEY_MS` (`port/in.c`);
  `IN_ClearKeysDown` must also drop the key that is down.
- Wolf4SDL's `itoa/ltoa` used `strlen` of the unfilled buffer; fixed (sprintf). newlib has
  `itoa` itself.
- The host test's clock moves only inside `xb_delay_ms` and per display update (SPI time);
  touch is read once a frame, so scripted taps must last longer than a frame.
- MINI404 boots the image but hangs in `lcd_wait_dma()` (no SPI6/DMA2 completion); doom's
  image does the same there.

## Decisions

| Decision | Why |
|---|---|
| Wolf4SDL, GPL v2 option | the most complete C port; offers GPL v2 for the id code |
| native 480-column 3D view, 6/5 taller pixels | best picture the display allows; CRT proportions |
| 8-bit frame buffer in SRAM, dirty-rect DMA push | fits next to the game in 192 KB; the panel only takes RGB666 |
| data in flash as stored (Huffman, Carmack+RLEW, VSWAP) | RAM is full; flash leaves room for more levels |
| no digitized sounds, AdLib -> MIDI square wave | the speaker is a beeper; reuses doom's player |
| no saves, no settings written | safety rule: nothing left behind |
| board code copied, not shared | the repo owner's instruction |
