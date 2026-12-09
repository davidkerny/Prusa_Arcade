# AGENTS.md: prusa_quake

Quake (MG24Quake engine) as a standalone firmware for Prusa xBuddy/XLBuddy printers
(STM32F427, 192 KB SRAM + 64 KB CCM, 2 MB flash, ILI9488 on SPI6, knob, GT911, beeper,
USB-A host). Data on a USB stick, per-level cache in internal flash sectors 10-23.
Start with HANDOFF.md (state, tests, printer checklist), SAFETY.md, DETAILS.md.

## Commands

```bash
make DATA=../../data/quake/id1 data
make bbf ; make bbf CACHE=off
make unit-test
make LIB32=<lib32 root> DATA=../../data/quake/id1 host-test
```

## Hard rules

- Never touch: I2C2 EEPROM, SPI5 xflash, OTP writes, backup SRAM, GT911 config, DXRAM
  (except the update flag on quit), option bytes (read only). Heaters off and steppers
  disabled first thing. Fans as the idle official firmware.
- Internal flash: only through `port/xbuddy/flash_cache.c` (`fc_erase`/`fc_program`), only
  sectors 10-23, only after `fc_init()` passed. Never compute sector numbers from addresses;
  never add sectors below 10. Any change there: rerun `make unit-test` and the SAFETY greps.
- Better the game crashes than the printer: on doubt disable the cache, show an error.
- No game data, no `.bbf` in git. VERSION < 1.0. Builds reproducible (no `__DATE__`).
- One folder per game: never edit other game folders or the top-level README here.
- RAM is full (SRAM 99.8 %, CCM stack ~24 KB): every new static buffer needs a cut elsewhere;
  DMA buffers must be in SRAM, CPU-only ones can go to CCM (`xbuddy.ld`).
- Docs: English, terse; update CHANGELOG.md, DETAILS.md numbers, HANDOFF.md state.

## xFLASH

Kerny's decision: the data cache moves to the official firmware's littlefs on the external
flash later. Read [XFLASH.md](XFLASH.md) before any xFLASH work. Until it is implemented and
approved, the rule stands: never touch SPI5 / xFLASH. Keep the cache backend swappable
behind `port/pcache.c` (`plat_flash_*`, `plat_cache_heal`).

## Flash cache rules (0.1.2)

- Rebuilt at every start; never trust old cache content. Commit marker (header) written
  last. Any inconsistency -> `plat_cache_heal()` (restart once, then error screen), never a
  silent reset and never a brick. Test: `make cache-test`.
- The stick may disappear at any time: `plat_data_read` waits (pause screen), never fatal.
