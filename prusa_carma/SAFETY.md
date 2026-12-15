# Safety and review guide

**State 0.0.1: this folder builds no firmware.** Nothing here runs on a printer: `make host`
builds a PC program, `make arm-probe` links an ELF only to measure it (`port/arm_probe.c` has
empty stubs, no vector table, no board code, and it is never packed into a `.bbf`).

## When the firmware comes (phase D in HANDOFF.md)

The board code will be copied unchanged from `../prusa_duke3d/platform/xbuddy/`, and this page
will carry prusa_duke3d's SAFETY.md claims, each with its grep or test over everything
compiled here (`platform port engine third_party`), before the first `.bbf`:

| What has to survive | Where it lives | Rule |
|---|---|---|
| Settings, calibration, Wi-Fi, Prusa Connect, statistics | EEPROM on I2C2 | never used |
| Languages, resources, crash dumps | external flash on SPI5 | never used |
| Power-panic data | backup SRAM | never touched |
| Touch configuration | GT911 registers | only the status register written |
| Bootloader | internal flash 0x08000000-0x0801FFFF | never erased or programmed |
| Board ID | OTP | read only |
| Heaters, motors, fans | | heaters off and steppers disabled first thing at reset; fans as the idle official firmware |

Plus, for this game:
- The engine's file writes must end in no-ops or RAM: there is no file system to write to.
  Dethrace writes through `DRfopen()` -> `OS_fopen()` (options, `KEYMAP_X.TXT` (a failed open
  is a FatalError there), save games, replays, numbered dumps in `utility.c`) and with plain
  `fopen()` in three places (`errors.c` DIAGNOST.TXT with diagnostics on, `opponent.c` path
  editing, `racestrt.c` a cheat writing `PROG.ACT`). The printer's `OS_fopen()` and the C
  library's `_open()` must refuse every write mode. The PC test's `OS_fopen()`
  (`port/os_host.c`) already refuses and logs writes, so a test never changes the game folder
  (the three plain `fopen()` calls are behind diagnostics, edit mode and a cheat).
- Network play stays out (`port/net_null.c` in every build).
- Version below 1.0 in `VERSION`, so the bootloader always sees the official firmware as
  newer.
