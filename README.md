# Prusa_Arcade

Games for Prusa 3D printers. Each game is a standalone firmware: you flash it **instead of**
the official firmware, like a firmware update. Flash the official `.bbf` again and the
printer is back, settings included.

An unofficial community project, not affiliated with Prusa Research.

## Games

| Folder | Game | Printers | Version, tested on |
|---|---|---|---|
| [prusa_doomed](prusa_doomed/) | DOOM: Jo Prusa fights his way to a spool of Prusament that grants immortality. | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL | 0.6.2: MK4, CORE One, XL |

Ideas: a ZX Spectrum emulator, Wolfenstein 3D.

## Before you flash any game

1. **Break off the "appendix"** on the printer's main board, or the bootloader refuses
   unsigned firmware. This voids the warranty and can't be undone.
2. Download the **official `.bbf`** for your printer (help.prusa3d.com): your way back.
3. Then follow the game's README.

## Rules for every game

Each game's `SAFETY.md` shows every rule in its code, with a command to check it.

- **Nothing heats, nothing moves.** First thing after reset: heaters off, stepper drivers
  disabled. Fans as on an idle printer with the official firmware.
- **Nothing the official firmware keeps is written:** the settings EEPROM, the external
  flash, the internal flash (bootloader), OTP, backup SRAM, the touch controller's
  configuration. No saved games either.
- **Version below 1.0**, so the bootloader always offers the official firmware as newer.
- **No game data and no firmware files in this repository** (no `.wad`, no ROMs, no `.bbf`).
  Each game builds them from data you provide, reproducibly.
- **One folder per game, self-contained:** its own engine, board code, tools, tests,
  licence and docs. A game never changes another game's folder.

## Layout

Every game folder has the same entry points:

| File | What |
|---|---|
| `README.md` | what it is, how to flash it, controls |
| `SAFETY.md` | every safety rule with its line of code and a check |
| `DETAILS.md` | sound, memory, hardware details, reporting problems |
| `CHANGELOG.md`, `VERSION` | what changed, the current version |
| `Makefile` | `make bbf` builds the firmware files, `make unit-test` the PC tests |

## Licence

Each folder has its own. `prusa_doomed`: GNU GPL v3 or later, the engine GPL v2 or later
(see [its README](prusa_doomed/README.md#licence)).
