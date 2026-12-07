# HANDOFF: prusa_wolf3d

## State

Version 0.1.0 (`VERSION`). Branch `prusa_wolf3d` of prusa_arcade. Tested on a PC only;
never run on a printer.

| Check | Result |
|---|---|
| `make unit-test` | OK: knob, touch, fan, LED and safe state logic |
| `make DATA=../../data/wl1 host-test` | OK: title, menus, all 10 WL1 maps in play order (secret exit, boss), 3 clicks = 3 shots each level, door and secret wall by click, touch cheat, death, victory, high scores, Quit; 77 screenshots |
| `make DATA=../../data/wl1 bbf` | 5 `.bbf`; xBuddy: flash 1 090 660 B of 1919 KB (55.5 %), SRAM 193 232 of 196 352 B, CCM 49 512 of 65 536 B |
| reproducibility | two clean builds: byte-identical `.bbf` (arm-none-eabi-gcc 16.2.0) |
| SAFETY.md greps | all pass as stated |

WL1 `.bbf` SHA-256 (0.1.0): mk4 `630f8b01…`, mk3.5 `8e17899b…`, coreone `7ac3c6c2…`,
coreonel `f65ba7fc…`, xl `d3d05c31…` (full hashes: `sha256sum build/*.bbf`).

## Open issues

1. **Not run on hardware.** First test: does the display show the title, do knob/touch
   work, what fps (logged every 5 s as `fps N.N`, visible on the error screen; frames are
   also counted in `xb_frames`). Estimate: at most ~14 fps from SPI time alone.
2. **MINI404** (`prusa-mk4-034`, no bootloader, vector stub at 0x08000000) boots the image
   but hangs in `lcd_wait_dma()` during the first `lcd_fill`; prusa_doomed's image does the
   same. MINI404 says its MK4 ili9488 works with the stock firmware, so the difference is
   likely how our register-level SPI6/DMA2 code waits for completion (`DMA2->HISR` TCIF5)
   vs. what the model sets. Not investigated.
3. **WL6 (60 levels)** untested (no files). The tools support it; the build refuses an
   image over 1919 KB. Measure with `tools/wolf_data.py DATA out.pack --report`.
4. **Licence:** Wolf4SDL offers the id code under GPL v2 (`engine/license-gpl.txt`, the
   plain v2 text; no "or later" statement found). The board code copied from prusa_doomed is
   GPL v3 or later there. GPL v3 code can't be combined into a GPL v2-only work, so the
   owner of prusa_doomed must confirm the board code may be used here under GPL v2 (or a
   GPL v2-or-later grant for the engine must be found; GPL v2 §9 may allow "any version"
   when none is specified, not relied on).
5. SRAM is 98.4 % full: new tables go to CCM (`XB_CCM`).
6. The boss map's door click is skipped by the host test (the boss is in the line of fire,
   so the click fires, as designed).

## Next steps

1. Flash `prusa_wolf3d-mk4-0.1.0.bbf` (or the matching printer) and report fps.
2. Resolve the licence question (issue 4).
3. If fps is low: send only the 3D view each frame (it already does), try 2 rows per DMA,
   profile `WallRefresh` / `ScaleShape` on the board.
4. WL6 sizes and, if it fits, a test with real WL6 files.

## Resume

```bash
cd prusa_wolf3d
make unit-test
make DATA=path/to/wl1 host-test   # build/host/run.log, build/host/contact-sheet.png
make DATA=path/to/wl1 bbf         # build/*.bbf
```

## Suggested row for the top-level README games table

```
| [prusa_wolf3d](prusa_wolf3d/) | Wolfenstein 3D (shareware episode, 10 levels; full game from your own files), 3D view at 480x320 | 0.1.0 | PC only |
```

Layout line: `prusa_wolf3d/   Wolfenstein 3D (Wolf4SDL), board code copied from prusa_doomed`
