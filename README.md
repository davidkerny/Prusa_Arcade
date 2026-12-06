# prusa_arcade

Games for Prusa 3D printers. Each game is a standalone firmware: you flash it **instead of**
the official firmware, the same way as a firmware update. Flash the official `.bbf` again
and the printer is back, settings included.

An unofficial community project, not affiliated with Prusa Research.

Česky: [README.cs.md](README.cs.md).

## Games

| Folder | Game | Printers | Status |
|---|---|---|---|
| [prusa_doomed](prusa_doomed/) | DOOM: Josef "Pepa" Prusa fights his way to a spool of Prusament that grants immortality. The shareware episode's maps that fit, his face in the status bar, music, LED effects | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL | 0.5.0 (XL not tested on a printer yet) |

Ideas for later: a ZX Spectrum emulator with more games to play on it, Wolfenstein 3D or
a similar game.

## Rules for every game

What [prusa_doomed/SAFETY.md](prusa_doomed/SAFETY.md) promises holds for every game here:

- Never write what the official firmware keeps: the settings EEPROM, the external flash,
  the bootloader, the option bytes. Flashing the official firmware restores everything.
- First thing at start: heaters off and motors disabled, like the official firmware when
  it is idle.
- Version below 1.0, so the bootloader always sees the official firmware as newer.
- No game data and no firmware files in this repository (no `.wad`, no ROMs, no `.bbf`).
  Each game builds them from data you provide.

## Layout

| Path | What |
|---|---|
| `prusa_doomed/` | DOOM: the engine (from GBADoom), the board layer for xBuddy and XLBuddy (`platform/xbuddy`), WAD tools, PC tests |

The board layer (display, knob, touch, speaker, status LEDs, safe state, `.bbf` packaging)
does not depend on Doom. When a second game arrives, it moves to a shared folder at the top
so that every game uses the same tested code.

## Licence

Each folder has its own. `prusa_doomed`: GNU GPL v3 or later, the engine GPL v2 or later
(see [its README](prusa_doomed/README.md#licence)).
