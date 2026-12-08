# AGENTS.md: prusa_duke3d

Duke Nukem 3D as a standalone firmware for Prusa printers (STM32F427, ILI9488 480x320 on
SPI6, knob, GT911 touch, beeper), behind the Prusa bootloader. Engine: next-hack's 256 KB RAM
port (MGM240). Board code copied from `../prusa_wolf3d` (originally prusa_doomed's).
Read HANDOFF.md (state, next steps) and DETAILS.md (numbers) first.

## Layout

| Path | What |
|---|---|
| `engine/buildengine/`, `engine/game/` | next-hack `3bc80aa`, not compiled yet; mark every change `#ifdef XBUDDY` |
| `engine/mgm240_port/` | next-hack's MGM240 board layer: reference only, never compile |
| `port/` | our side: `main.c` (board test stub for now), `i_xbuddy.h` (input hooks) |
| `platform/xbuddy/` | board code (startup, safe state, LCD, touch, input, audio, fans, LEDs, `xbuddy.ld`) |
| `tools/grp_report.py` | GRP size report; `mcugrpcvt.py` next-hack's GRP converter |
| `tools/pack_bbf.py`, `tools/unit_test/` | `.bbf` per printer; board logic tests |

## Hard rules

- Never touch: I2C2 (EEPROM), SPI5 (external flash), flash erase/program, OTP writes,
  backup SRAM, GT911 config, DXRAM (except the update flag on quit). Heaters off and
  steppers disabled first thing at reset. Fans as an idle official firmware.
- The engine saves games/options to flash on the MGM240: on xBuddy those must be no-ops or
  RAM only.
- Every claim in SAFETY.md has a grep or test; extend the greps to engine files once they
  are compiled, rerun after a change.
- No game data (GRP, CON, ART, MAP, VOC, generated `con_file.h`/`tables.h`) and no `.bbf`
  in git. Version < 1.0 (`VERSION`). Reproducible build.
- Do not edit another game's folder or the top-level README from this folder's work.
- Docs: English, terse; update CHANGELOG.md.
