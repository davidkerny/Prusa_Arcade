# Prusa_Arcade

Games for Prusa 3D printers. Each game is a standalone firmware: you flash it **instead of**
the official firmware, like a firmware update. Flash the official FW `.bbf` and the
printer is back, original settings and calibrations included.

An unofficial community project, not affiliated with Prusa Research.

<p align="center">
  <a href="images/doom.jpg"><img src="images/doom.jpg" width="32%" alt="DOOM title screen on a Prusa printer"></a>
  <a href="images/wolf3d.jpg"><img src="images/wolf3d.jpg" width="32%" alt="Wolfenstein 3D title screen on a Prusa printer"></a>
  <a href="images/zx_spectrum.jpg"><img src="images/zx_spectrum.jpg" width="32%" alt="ZX Spectrum emulator running Elite on a Prusa MK4 with a USB keyboard"></a>
</p>

## Games

| Folder | Game | Printers | Version, tested on |
|---|---|---|---|
| [prusa_doomed](prusa_doomed/) | **DOOM**: Jo Prusa fights his way to a spool of Prusament that grants immortality. | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL | 0.7.0: MK4, CORE One, XL (hi-res: MK4) |
| [prusa_wolf3d](prusa_wolf3d/) | **Wolfenstein 3D**: episode 1 (10 levels) from the shareware data, 480×256 3D view. | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL | 0.1.0: MK4, MK3.5, CORE One |
| [ZX_Spectrum_Emulator](ZX_Spectrum_Emulator/) | **ZX Spectrum** 48K/128K emulator: games (.tap, .tzx, .z80, .sna) from a USB drive; knob, touch, USB keyboard, mouse and gamepad. | MK4, MK3.5, CORE One, CORE One L | 0.1.6: works on the printers (USB drive, hub, keyboard, mouse) |

Ready-made `.bbf` files are on the [Releases](../../releases) page.

## Before you flash any game

1. **Break off the "appendix"** on the printer's main board, or the bootloader refuses
   unsigned firmware.
2. Download the **official firmware `.bbf`** for your printer (help.prusa3d.com) to restore it back to original..
3. Then follow the game's README.

## Rules for every game

Each game's `SAFETY.md` shows every rule in its code, with a command to check it.

- **Nothing heats, nothing moves.** First thing after reset: heaters off, stepper drivers
  disabled, fans as on an idle printer.
- **Nothing the official firmware keeps is overwritten:** the settings EEPROM, the external
  flash, the bootloader, the option bytes.
- **Version below 4.0**, so the bootloader always sees the official firmware as newer.
- **No licensed game data and no firmware files in this repository** (no `.wad`, no game
  ROMs, no `.bbf`). Each game builds them from data you provide.
- **One folder per game, self-contained:** its own engine, board code, tools, tests,
  licence and docs. A game never changes another game's folder.

## Layout

| Path | What |
|---|---|
| `prusa_doomed/` | DOOM: engine (GBADoom), board layer for xBuddy and XLBuddy, WAD tools, PC tests |
| `prusa_wolf3d/` | Wolfenstein 3D: engine (Wolf4SDL), board layer copied from prusa_doomed, data tools, PC tests |
| `ZX_Spectrum_Emulator/` | ZX Spectrum: emulator core (z80emu), USB host (TinyUSB + FatFs), board layer for xBuddy, PC tests |

Each game folder has `README.md` (flash it, controls), `SAFETY.md`, `VERSION` and a
`Makefile` with `make bbf` and PC tests. For further development,
`prusa_wolf3d` also has `AGENTS.md` (project context) and `HANDOFF.md` (current state).

Open questions:
- Move the board layer (display, knob, touch, speaker, LEDs, safe state, `.bbf` packaging)
  to a shared folder? Today each game carries its own copy, so a fix must go to each.
- Add `AGENTS.md` and `HANDOFF.md` to the other games too?

## Licence

Each folder has its own (see its README):
- `prusa_doomed`: GNU GPL v3 or later, the engine GPL v2 or later.
- `prusa_wolf3d`: GNU GPL v2 (the engine's licence).
- `ZX_Spectrum_Emulator`: GNU GPL v3.
