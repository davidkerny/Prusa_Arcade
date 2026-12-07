# Prusa_Arcade

Games for Prusa 3D printers. Each game is a standalone firmware: you flash it **instead of**
the official firmware, the same way as a firmware update. Flash the official `.bbf` again
and the printer is back, settings included.

An unofficial community project, not affiliated with Prusa Research.


## Games

| Folder | Game | Printers | Status |
|---|---|---|---|
| [prusa_doomed](prusa_doomed/) | DOOM: Jo Prusa fights his way to a spool of Prusament that grants immortality. | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL | v0.6.2 Tested on MK4, XL, Core |
| [ZX_Spectrum_Emulator](ZX_Spectrum_Emulator/) | ZX Spectrum 48K/128K emulator: games (.tap, .tzx, .z80, .sna) from a USB drive; knob, touch, USB keyboard, mouse and gamepad. | MK4, MK3.5, CORE One, CORE One L | v0.1.0 Untested on hardware |

Future plans: ZX Spectrum emulator with more games to play, Wolfenstein 3D

## Rules for every game

What [prusa_doomed/SAFETY.md](prusa_doomed/SAFETY.md) promises holds for every game here:

- Each game source code is stored in a separate folder within the repository.
- Never overwrite what the official firmware keeps: the EEPROM contents, the external flash,
  the bootloader, the option bytes. Flashing the official firmware restores everything.
- First thing at start: heaters off and motors disabled, as the official firmware when idle.
- Version below 4.0, so the bootloader always sees the official firmware as newer.
- No licensed game data and no firmware files in this repository (such as `.wad`, no ROMs, no `.bbf`).
  Each game builds them from data you provide.

## Layout

| Path | What |
|---|---|
| `prusa_doomed/` | DOOM: the engine (from GBADoom), the board layer for xBuddy and XLBuddy (`platform/xbuddy`), WAD tools, PC tests |
| `ZX_Spectrum_Emulator/` | ZX Spectrum: emulator core (z80emu), USB host (TinyUSB + FatFs), board layer for xBuddy (`platform/xbuddy`), PC tests |

To be determined / Future plans: 
Move the board layer (display, knob, touch, speaker, status LEDs, safe state, `.bbf` packaging)
in a shared folder so that every game uses the same tested code? How to maintain reverse compatibility?
Make handoff files with context and skill distills from each project for future development?

## Licence

Each folder has its own. `prusa_doomed`: GNU GPL v3 or later, the engine GPL v2 or later
(see [its README](prusa_doomed/README.md#licence)).
