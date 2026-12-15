# AGENTS.md: prusa_carma

Carmageddon (Dethrace + BRender 1.3.2 software renderer) for Prusa printers with an xBuddy
board (STM32F427, 192 KB SRAM + 64 KB CCM, 1919 KB flash for the firmware, ILI9488 on SPI6,
knob, GT911, beeper, USB-A host). **In development: no firmware yet, PC test and ARM size
probe only.** Start with HANDOFF.md (state, plan), DETAILS.md (numbers), SAFETY.md.

## Layout

| Path | What |
|---|---|
| `engine/dethrace/` | Dethrace `776c14c` (`DETHRACE/` game, `harness/` its platform glue, `S3/` sound); edits `#ifdef PRUSA_CARMA` |
| `engine/brender/` | BRender 1.3.2 fork `d874c6f`: `core/`, `drivers/softrend`, `drivers/pentprim`, `drivers/virtual_fb`, `x86emu/`; edits `#ifdef PRUSA_CARMA` |
| `engine/inih/`, `engine/UPSTREAM.md` | ini parser (harness); sources, commits, what was left out |
| `port/carma_port.h` | the hooks between engine and platform |
| `port/host_main.c`, `plat_host.c`, `os_host.c` | the PC test: main, headless tHarness_platform, OS layer |
| `port/mem_track.c` | `carma_alloc()`: every engine allocation, statistics per memory class, emulated heap limit |
| `port/script.c`, `key_names.h` | test scripts (frames, keys, shots, mem) |
| `port/net_null.c`, `smack_null.c` | no network play, no Smacker videos (all builds) |
| `port/arm_probe.c`, `tools/arm_probe.ld`, `tools/static_ram.py` | ARM size probe (not a firmware) |
| `tools/host_test/` | test scripts (`*.txt`), contact sheet |
| `tools/unit_test/` | PC unit tests |

## Commands

```bash
make host                         # build/host/carmahost
make DATA=../../data/carma host-test   # DATA = the folder that holds DATA/ (demo or game)
make arm-probe                    # build/arm/report.txt: flash, static RAM, biggest symbols
make unit-test
```

Needs gcc with 32-bit support (gcc-multilib) and arm-none-eabi-gcc + newlib (HANDOFF.md,
Environment).

## Hard rules

- No game data (anything from Carmageddon's `DATA/`: `.PIX .MAT .DAT .ACT .TXT .FLI .PAL`,
  demo zips) and no `.bbf` in git. Data lives outside the repo; `.gitignore` covers the usual
  extensions.
- Engine edits only under `#ifdef PRUSA_CARMA`, so upstream behaviour stays readable; list
  bigger ones in CHANGELOG.md. A table made `const` needs proof that nothing writes it: the
  compiler with warnings on that file, and a test if the access pattern changes (see
  `tools/unit_test/token_test.c`).
- Every new static buffer or table in RAM costs: rerun `make arm-probe` and update
  DETAILS.md's numbers.
- When the board code arrives: the rules of prusa_duke3d's AGENTS.md and SAFETY.md apply
  unchanged (never touch I2C2 EEPROM, SPI5 xFLASH, flash erase/program, OTP writes, backup
  SRAM, GT911 config; heaters off and steppers disabled first thing; fans as the idle
  official firmware). VERSION < 1.0. Reproducible builds (no `__DATE__`).
- One folder per game: never edit other game folders from this folder's work.
- Docs: English, terse; update CHANGELOG.md, DETAILS.md, HANDOFF.md.
