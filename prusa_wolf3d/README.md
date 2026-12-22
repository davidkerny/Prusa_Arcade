# prusa_wolf3d: Wolfenstein 3D for Prusa printers

**TL;DR:** Wolfenstein 3D (the shareware episode, 10 levels, or all 60 levels of the full
game if you own it) as a standalone firmware for Prusa printers. The 3D view is drawn at the
display's full 480x320. Flash it like a firmware update; flash the official firmware to go
back. It never touches the printer's settings, calibration or external flash: check it in
the code, and build it yourself from your own game files.

A fan homage, not affiliated with Prusa Research or id Software. Part of
[prusa_arcade](../README.md). Status: 0.1.0, tested on the MK4, MK3.5, CORE One and XL
([HANDOFF.md](HANDOFF.md)).

<p align="center"><a href="../images/wolf3d_xl.jpg"><img src="../images/wolf3d_xl.jpg" width="60%" alt="Wolfenstein 3D on a Prusa XL"></a></p>

## Printers

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_wolf3d-mk4-<version>.bbf` |
| MK3.5, MK3.5S | `prusa_wolf3d-mk3.5-<version>.bbf` |
| CORE One | `prusa_wolf3d-coreone-<version>.bbf` |
| CORE One L | `prusa_wolf3d-coreonel-<version>.bbf` |
| XL | `prusa_wolf3d-xl-<version>.bbf` |

All but the XL have the xBuddy board and get the same program, but each model needs its own
file: the bootloader checks the printer model in the `.bbf` header. The XL (XLBuddy) has its
own build. The board code is prusa_doomed's, copied.

## Run it on the printer

1. **Break off the "appendix"** on the xBuddy (XL: XLBuddy) board, or the bootloader refuses
   unsigned firmware. This voids the warranty and can't be undone.
2. Download the **official `.bbf`** for your printer (help.prusa3d.com): your way back.
3. Let the hotend cool below 50 °C. Copy `prusa_wolf3d-<printer>-<version>.bbf` to a USB
   stick, select it in the printer's file list, confirm. The bootloader asks about an older
   version (it stays below 1.0 on purpose): confirm.
4. The game starts. The controls are in the game: main menu > Controls.

**Back to the official firmware:** only the official `.bbf` on the USB stick, then main menu
> Quit and click (or hold the knob 10 s, then click): the bootloader flashes it like any
update.

## Controls

| Action | Control |
|---|---|
| turn | knob |
| fire | click: one click = one shot |
| open a door, push a secret wall, press the elevator switch | click facing it, close by (no enemy in the line of fire) |
| walk forward / back | hold the top / bottom of the left half of the screen |
| next weapon | tap the right half of the screen |
| menu | hold the knob 1 s; in menus turn, click = select, hold = back |
| quit to the bootloader | main menu > Quit, or hold the knob 10 s |

Without a touch screen a double click starts / stops walking. Always run is on. Knob turns
the wrong way? Build with `make CFLAGS_EXTRA=-DENCODER_INVERT=1`.

## Is it safe? Check it yourself

| It never... | So... |
|---|---|
| uses the EEPROM's bus (I2C2) or the external flash (SPI5) | settings, calibration, Wi-Fi and Prusa Connect stay |
| erases or writes the internal flash, programs OTP | the bootloader and the board's identity stay |
| writes the touch controller's configuration | touch works as before with the official firmware |
| switches on a heater or a stepper driver | nothing heats up or moves |
| saves anything (no saved games, no settings) | nothing is left behind |

- **[SAFETY.md](SAFETY.md)** lists every claim with its line of code and a command to check it.
- The build is reproducible: the same commit and the same game files give the same `.bbf`.

## Build it yourself

Needs `arm-none-eabi-gcc` with newlib (tested 16.2), `python3`, and the game files, which
are not in this repository. Shareware Wolfenstein 3D 1.4 (`1wolf14.zip`, freely
distributable), the 8 files of episode 1 in one folder:

| File | SHA-256 |
|---|---|
| AUDIOHED.WL1 | `39351624ae6f8eef4b873e060c1a6f3e5ee7e81c4939c485275a89b145336338` |
| AUDIOT.WL1 | `1e2c9ae30398a14c61a4ddd39aabaa0dbcc984cc4924a3e51df75574c259cfb9` |
| GAMEMAPS.WL1 | `a6a6654b342f2c027bcb22bfce0a41f9fc0063b775e9e4da0c771970e53e11aa` |
| MAPHEAD.WL1 | `3458f661c9b875bca99ea22a7267771fad8f2a33c699ea732cf7c3322909bf8c` |
| VGADICT.WL1 | `59878fec65f033b00dbb1240317d1793f5858213dc8013b4d68f9ac8b45b0c80` |
| VGAGRAPH.WL1 | `d5176f843c53415132db199c19f38591eaf3cedd35a4f7eb2698c1865d83030d` |
| VGAHEAD.WL1 | `f4cc800dc8444373092d4eaa5d6ab59d63d23a510a9d38b73ca9b3dbb700d18b` |
| VSWAP.WL1 | `698f217257e2cbb951a4d110ba09140291f38d0121b3784d1d6be59c03a6b47b` |

The full game (`*.WL6`, version 1.4) works the same way (not tested yet: see DETAILS.md).

```bash
make DATA=path/to/wl1 bbf
```

The `.bbf` files land in `build/`. Tests on a PC:

```bash
make unit-test
```

```bash
make DATA=path/to/wl1 host-test
```

Testing on a printer: a hidden cheat switches god mode on (and off again). Tap the right and
left halves of the screen by turns, 20 times each, at most 0.5 s apart.

> A `.bbf` built from the shareware files contains them (converted). Share it only where the
> shareware licence allows; never share one built from the full game.

## More

- [DETAILS.md](DETAILS.md): rendering, sound, memory, the XL, the engine changes, reporting
  problems.
- [CHANGELOG.md](CHANGELOG.md): what changed in each version (file `VERSION`).
- [AGENTS.md](AGENTS.md), [HANDOFF.md](HANDOFF.md): for whoever works on it next.

## Licence

GPL v2 ([LICENSE](LICENSE)), the licence Wolf4SDL offers for the Wolfenstein 3D code
(`engine/license-gpl.txt`, or id's original licence `engine/license-id.txt`). The board code
in `platform/` and `tools/` comes from prusa_doomed (GPL v3 or later there); its author,
David Kerny, also licenses it here under GPL v2. CMSIS headers Apache 2.0. No game data.
