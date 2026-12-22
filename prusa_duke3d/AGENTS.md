# AGENTS.md: prusa_duke3d

Duke Nukem 3D as a standalone firmware for Prusa printers (STM32F427, ILI9488 480x320 on
SPI6, knob, GT911 touch, beeper), behind the Prusa bootloader. Engine: next-hack's 256 KB RAM
port (MGM240). Board code copied from `../prusa_wolf3d` (originally prusa_doomed's).
Read HANDOFF.md (state, build flow, next steps) and DETAILS.md (numbers) first.

## Layout

| Path | What |
|---|---|
| `engine/buildengine/`, `engine/game/*.c` | next-hack `3bc80aa`, compiled; mark every change `#ifdef XBUDDY` |
| `engine/game/audiolib/`, `engine/game/midi/` | vendored, not compiled (some headers included) |
| `engine/mgm240_port/` | next-hack's MGM240 board layer: reference only, never compile |
| `port/` | our side: `duke_port.c` + `nh/*.h` (his port API), `xb_main.c` (printer, also the qemu cachegen), `host_main.c` (PC test), `controls.c` (mouse, keyboard, double tap to keys and turning), `script.c` (test scripts) |
| `platform/xbuddy/` | board code (startup, safe state, LCD, touch, input, audio, fans, LEDs, `xbuddy.ld`), `usb.c` + `tusb_config.h` (USB host, xBuddy only) |
| `third_party/zlib`, `third_party/cmsis`, `third_party/tinyusb` | inflate only; device headers; TinyUSB host + hub + HID (the files the build uses, from `../ZX_Spectrum_Emulator`) |
| `tools/duke_pack.py`, `tiles.txt`, `make_data.py`, `attach_data.py` | data pack, tile priorities, pack + flash cache per image, appending it |
| `tools/compilecons.c`, `gen_con.py`, `gen_tables.py`, `gen_level.py` | generated headers from the GRP (`build/gen/`) |
| `tools/cachegen.txt`, `tools/host_test/` | cachegen script; host test scripts and contact sheets |
| `tools/pack_bbf.py`, `tools/unit_test/` | `.bbf` per printer; board logic and colour order tests (no GRP) |
| `tools/grp_report.py`, `mcugrpcvt.py` | GRP size report; next-hack's GRP converter |

## Hard rules

- Never touch: I2C2 (EEPROM), SPI5 (external flash), flash erase/program, OTP writes,
  backup SRAM, GT911 config, DXRAM (except the update flag on quit). Heaters off and
  steppers disabled first thing at reset. Fans as an idle official firmware.
- USB-A port (xBuddy): host for mice and keyboards only, no mass storage; its power off for
  good on over-current.
- The engine saves games/options to flash on the MGM240: on xBuddy those are no-ops
  (`port/nh/ext_memory.h`); keep them no-ops or RAM only. The flash cache is compared,
  never written.
- next-hack's external-flash addresses (0x40000000-0x41FFFFFF) are the STM32's peripheral
  space: reach them only through `extMem*()` / `xb_read()`.
- Pixels go to the display as bytes B, G, R (`platform/xbuddy/lcd.c`), the order of the engine's
  own palette: no swap anywhere (0.2.0 had one). The printer and the tests' pictures both get
  them from `xb_lcd_pixels()`; keep it so.
- Every claim in SAFETY.md has a grep or test over everything compiled; rerun after a change.
- No game data (GRP, CON, ART, MAP, VOC, generated `con_file.h`/`tables.h`/`level_defs.h`)
  and no `.bbf` in git. Version < 1.0 (`VERSION`). Reproducible build.
- Do not edit another game's folder or the top-level README from this folder's work.
- Docs: English, terse; update CHANGELOG.md.
