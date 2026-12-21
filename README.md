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
| [ZX_Spectrum_Emulator](ZX_Spectrum_Emulator/) | **ZX Spectrum** 48K/128K emulator: games (.tap, .tzx, .z80, .sna) from a USB drive; knob, touch, USB keyboard, mouse and gamepad. | MK4, MK3.5, CORE One, CORE One L | 0.1.6: runs on xBuddy (USB drive, hub, keyboard, mouse) |
| [prusa_duke3d](prusa_duke3d/) | **Duke Nukem 3D**: level E1L1 (Hollywood Holocaust) best with a USB mouse and keyboard through a hub, touch and knob work too. | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L | 0.2.0: runs on xBuddy, fairly playable frame rates |
| [prusa_quake](prusa_quake/) | **Quake**: shareware episode 1 in 256 KB of RAM. Game data from a USB stick, slow to load. **Experimental:** the `-xflash` builds write a level cache to the printer's external flash (see below). | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL (no `-xflash`) | 0.2.0 alpha: MK4 (`-xflash`) |
| [prusa_carma](prusa_carma/) | **Carmageddon** *(work in progress)*: the freeware demo's race, pedestrians and blood included, on the Dethrace engine with BRender's original software renderer. **No game on the printer yet**: a render demo firmware to flash. | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L (render demo; no XL for now) | 0.0.8 WIP: render demo on an xBuddy printer (5-16 ms a frame); the game runs on a PC and on an emulated printer CPU |

Ready-made `.bbf` files are on the [Releases](../../releases) page. 

**Carmageddon, work in progress** ([prusa_carma](prusa_carma/) 0.0.8, Dec 2026). The game runs
headless on a PC and on an emulated Cortex-M4 (the printer's CPU) from the freeware demo's data.
A loaded race is saved as a machine snapshot and split into what goes into the printer's RAM, its
flash and nowhere (`make snapshot-check`: two drives play on from the snapshot without writing to
flash or touching what the printer will not have). Still to fit: RAM 265.5 KB against 255.75 KB (9.8 KB over) and the flash image ~2.76 MB
against 1.9 MB (~780 KB over: the external flash or data cuts, still to decide). Decided so far:
pedestrians and blood stay, a 192x120 3D view, controls without USB (left part of the touchscreen
throttle and brake, the knob steering and handbrake, the knob held 4 s for the menu). The render
demo measured on a printer: 5.1-16 ms to render a 256x128 frame, 18.8 ms to push it to the
display. State and plan: [HANDOFF.md](prusa_carma/HANDOFF.md); decisions and the RAM budget per
version: [MEETINGS.md](prusa_carma/MEETINGS.md).

## What they run on

The printer's own main board, nothing added: **xBuddy** (MK3.5, MK3.9, MK4, CORE One,
CORE One L) or **XLBuddy** (XL).

| | |
|---|---|
| MCU | STM32F427: one ARM Cortex-M4F core at 168 MHz |
| RAM | 256 KB (192 KB + 64 KB for the CPU only), no external RAM |
| Flash | 2 MB in the chip: the Prusa bootloader 128 KB, the game 1.9 MB, code and data together |
| Display | 3.5" 480×320 colour LCD on SPI: a full screen takes 88 ms |
| Controls | knob, touch screen where the printer has one, USB-A port (flash drive, keyboard, mouse, gamepad: the games that use them) |
| Sound | the printer's beeper |

For scale: DOOM (1993) asked for a 386 with 4 MB of RAM, Duke Nukem 3D (1996) for a 486 with
8 MB, Quake (1996) for a Pentium 75 MHz with 8 MB, Carmageddon (1997) for a Pentium with 16 MB. Quake here runs in 256 KB, 20 KB less than
MG24Quake (276 KB), the port it builds on and the smallest Quake we knew of.

## Before you flash any game

1. **Break off the "appendix"** on the printer's main board, or the bootloader refuses
   unsigned firmware.
2. Download the **official firmware `.bbf`** for your printer (help.prusa3d.com) to restore it back to original..
3. Then follow the game's README.

Flashing and playing is at your own risk: no warranty, and the authors take no responsibility
for any damage.

## Rules for every game

Each game's `SAFETY.md` shows every rule in its code, with a command to check it.

- **Nothing heats, nothing moves.** First thing after reset: heaters off, stepper drivers
  disabled, fans as on an idle printer.
- **Nothing the official firmware keeps is overwritten:** the settings EEPROM, the external
  flash, the bootloader, the option bytes. **One exception:** the `-xflash` builds of
  prusa_quake write one file, `/quake/cache.bin`, into the official firmware's file system on
  the external flash. Tested: the official firmware flashed back afterwards and lost nothing.
  Still experimental; the other prusa_quake builds keep this rule.
- **Version below 4.0**, so the bootloader always sees the official firmware as newer.
- **No licensed game data and no firmware files in this repository** (no `.wad`, no game
  ROMs, no `.bbf`). Each game builds them from data you provide. **Exception while it is being
  developed:** prusa_carma keeps the freeware Carmageddon demo (`prusa_carma/data/carmdemo.zip`);
  settled before its release.
- **One folder per game in this repository, self-contained:** its own engine, board code, tools, tests,
  licence and docs. No shared files so far.

## Layout

| Path | What |
|---|---|
| `prusa_doomed/` | DOOM: engine (GBADoom), board layer for xBuddy and XLBuddy, WAD tools, PC tests |
| `prusa_wolf3d/` | Wolfenstein 3D: engine (Wolf4SDL), board layer copied from prusa_doomed, data tools, PC tests |
| `ZX_Spectrum_Emulator/` | ZX Spectrum: emulator core (z80emu), USB host (TinyUSB + FatFs), board layer for xBuddy, PC tests |
| `prusa_duke3d/` | Duke Nukem 3D: engine (next-hack 256 KB RAM port), board layer from prusa_wolf3d, USB host from ZX_Spectrum_Emulator, GRP tools, PC and qemu tests |
| `prusa_quake/` | Quake: engine (MG24Quake by next-hack), board layer from prusa_wolf3d / prusa_doomed, USB host from ZX_Spectrum_Emulator, littlefs for the xFLASH cache, PAK tools, PC tests |
| `prusa_carma/` | Carmageddon, in development: engine (Dethrace + BRender 1.3.2), headless PC test, the game on an emulated Cortex-M4 (Unicorn) with the snapshot builder (RAM/flash/code split, RAM budget), ARM size probe, render demo firmware on prusa_duke3d's board layer |

Each game folder has `README.md` (flash it, controls), `SAFETY.md`, `VERSION` and a
`Makefile` with `make bbf` and PC tests. For further development,
`prusa_wolf3d`, `prusa_duke3d`, `prusa_quake` and `prusa_carma` also have `AGENTS.md` (project context) and `HANDOFF.md`
(current state); `prusa_carma` also `MEETINGS.md` (decisions and printer results per version).

Open questions:
- Move the board layer (display, knob, touch, speaker, LEDs, safe state, `.bbf` packaging)
  to a shared folder? Today each game carries its own copy, so a fix must go to each.
- Add `AGENTS.md` and `HANDOFF.md` to the other games too?

## Licence

Each folder has its own (see its README):
- `prusa_doomed`: GNU GPL v3 or later, the engine GPL v2 or later.
- `prusa_wolf3d`: GNU GPL v2 (the engine's licence).
- `ZX_Spectrum_Emulator`: GNU GPL v3.
- `prusa_duke3d`: GNU GPL v3; the game code GPL v2 or later, the Build engine files under Ken
  Silverman's BUILD licence (non-commercial).
- `prusa_quake`: GNU GPL v3; MG24Quake and the Quake engine GPL v2 or later, littlefs
  BSD-3-Clause.
- `prusa_carma`: GNU GPL v3 (Dethrace's licence; its README adds non-commercial use with
  assets from an owned copy), BRender MIT.
