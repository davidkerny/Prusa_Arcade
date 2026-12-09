# AGENTS.md: prusa_quake

Quake (MG24Quake engine) as a standalone firmware for Prusa xBuddy/XLBuddy printers
(STM32F427, 192 KB SRAM + 64 KB CCM, 2 MB flash, ILI9488 on SPI6, knob, GT911, beeper,
USB-A host). Data on a USB stick, per-level cache in internal flash sectors 10-23.
Start with HANDOFF.md (state, tests, printer checklist), SAFETY.md, DETAILS.md.

## Commands

```bash
make DATA=../../data/quake/id1 data
make bbf-all                    # game, -cacheoff, -xflash
make unit-test
make LIB32=<lib32 root> DATA=../../data/quake/id1 host-test   # also cache-test, xflash-test
```

## Hard rules

- Never touch: I2C2 EEPROM, SPI5 xflash (except the -xflash builds, rules below), OTP writes, backup SRAM, GT911 config, DXRAM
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

## xFLASH (-xflash builds, Kerny approved, xBuddy only, never XL/MINI)

Reference: [XFLASH.md](XFLASH.md) (option (a)). Read it before touching any of this.
- Only `port/xbuddy/xflash.c` talks to the chip (`xf_*`; SPI pins/mode in
  `xflash_hal_stm32.c`). Erase/program only 0x043000-0x7FFFFF (blocks 0-66 never), only
  4 KB erase (0x20) and page program (0x02), only after the W25Q64 IDs. `make unit-test`.
- Only `port/xcache.c` uses littlefs: vendored v2.8.0 unmodified (`third_party/littlefs`,
  compiled through `port/lfs_glue.c`), official config exactly. Never `lfs_format`; any
  mount/stat/geometry doubt = cache off. Only `/quake` and `/quake/cache.bin` are written.
  Free-space rule and the error rule (stop, remove `/resources_revision`) in xcache.c head.
- After an lfs error: no further call on that mount (a close could write stale state).
- Any change: `make unit-test xflash-test`, check `mkxflash check` says official files
  unchanged; the SAFETY.md xFLASH greps.
- Check a new official firmware release (XFLASH.md "Open points") before trusting the
  layout: `w25x.hpp`, `littlefs_flash_device.hpp`, `lfs.h` version.

## Flash cache rules (0.1.2)

- Rebuilt at every start; never trust old cache content. Commit marker (header) written
  last. Any inconsistency -> `plat_cache_heal()` (restart once, then error screen), never a
  silent reset and never a brick. Test: `make cache-test`.
- The stick may disappear at any time: `plat_data_read` waits (pause screen), never fatal.
