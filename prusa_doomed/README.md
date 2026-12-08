# prusa_doomed: DOOM for Prusa printers

> *One man. One spool. One shot at immortality.*
>
> Beyond the last door of a demon-infested base waits a spool of Prusament so pure that
> whoever holds it can never die. Jo Prusa sets out to claim it. Will he succeed?
>
> **Help Pepa get his spool of Prusament.**

**TL;DR:** DOOM (the shareware maps E1M1 and E1M9) as a standalone firmware for Prusa
printers. Flash it like a firmware update; flash the official firmware to go back. It never
touches the printer's settings, calibration or external flash: check it in the code, and
build it yourself. Will you get to reach the Prusament spool easter egg?

A fan homage, not affiliated with Prusa Research or id Software. Part of
[prusa_arcade](../README.md).

## Printers

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_doomed-mk4-<version>.bbf` |
| MK3.5, MK3.5S | `prusa_doomed-mk3.5-<version>.bbf` |
| CORE One | `prusa_doomed-coreone-<version>.bbf` |
| CORE One L | `prusa_doomed-coreonel-<version>.bbf` |
| XL | `prusa_doomed-xl-<version>.bbf` |

All but the XL have the xBuddy board (same MCU in every revision) and get the same program.
Still, each model needs its own file: the bootloader checks the printer model written in the
`.bbf` header and refuses another model's file (Prusa-Firmware-Buddy `CMakeLists.txt`: MK4
1.4.0, MK3.5 1.3.5, CORE One 7, CORE One L 8). The XL (XLBuddy board) has its own build.

**Hi-res (experimental):** `prusa_doomed-hires-<printer>-<version>.bbf` draws the 3D view at
the display's full 480 x 256 (4x the pixels, sharper far away), not yet tested on a printer:
it may run slower. Build: `make HIRES=1 IWAD=doom1.wad bbf`, details in [DETAILS.md](DETAILS.md).

## Run it on the printer

1. **Break off the "appendix"** on the xBuddy (XL: XLBuddy) board, or the bootloader refuses
   unsigned firmware. This voids the warranty and can't be undone.
2. Download the **official `.bbf`** for your printer (help.prusa3d.com): your way back.
3. Let the hotend cool below 50 °C. Copy `prusa_doomed-<printer>-<version>.bbf` to a USB
   stick, reboot the printer, while repeatedly clicking the encoder. On the firmware update
   screen, confirm the update and select to ignore the failed firmware signature verification.
5. The game starts. The controls are in the game: main menu > READ THIS!

**Back to the official firmware:** Copy the official firmware `.bbf` onto the USB stick. Restart
the printer, while clicking the encoder knob. the bootloader flashes the original printer FW.

## Controls

| Action | Control |
|---|---|
| turn | knob |
| fire | click: one click = one shot |
| open a door, press a switch | click with it right ahead |
| walk forward / back | hold the top / bottom of the left half of the screen |
| next weapon | tap the right half of the screen |
| menu | hold the knob 1 s; in menus turn, click = select, hold = back |
| quit to the bootloader | main menu > QUIT GAME, or hold the knob 10 s |

Sliders (Sound Volume, Gamma): a click is one step up, past the top back to 0 (sound off). Too dark? Options > Gamma (it starts at 2 of 4). 
Knob turns the wrong way? Build with `make CFLAGS_EXTRA=-DENCODER_INVERT=1`.

## Is it safe? Check it yourself

| It never... | So... |
|---|---|
| uses the EEPROM's bus (I2C2) or the external flash (SPI5) | settings, calibration, Wi-Fi and Prusa Connect stay |
| erases or writes the internal flash, programs OTP | the bootloader and the board's identity stay |
| writes the touch controller's configuration | touch works as before with the official firmware |
| switches on a heater or a stepper driver | nothing heats up or moves |
| saves anything (no saved games, no settings) | nothing is left behind |

- All of it is here and open source: the code, the build, the tests.
- **[SAFETY.md](SAFETY.md)** lists every claim with its line of code and a command to check it.
- The build is reproducible: the same commit and the same `doom1.wad` give the same `.bbf`,
  byte for byte (from a git checkout: the date compiled in is the commit's). Build it yourself
  and compare it with a downloaded file.

## Build it yourself

Needs `arm-none-eabi-gcc` (tested 13.2; Ubuntu: `gcc-arm-none-eabi`, `libnewlib-arm-none-eabi`),
`python3` and the shareware `doom1.wad` 1.9 (SHA-256 `1d7d43be501e67d927e415e0b8f3e29c3bf33075e859721816f652a526cac771`),
which is not in this repository.

```bash
make IWAD=doom1.wad bbf
```

The `.bbf` files land in `build/`. Tests on a PC (the host test needs `gcc-multilib`):

```bash
make unit-test
```

```bash
make IWAD=doom1.wad host-test
```

```bash
make IWAD=doom1.wad audio-preview
```

Testing on a printer: For easier testing, a hidden cheat switches god mode on (and off again). Tap the right and
left halves of the screen by turns, 20 times each, at most 0.5 s apart.

> A `.bbf` contains modified shareware DOOM data, which may only be redistributed unmodified.

## More

- [DETAILS.md](DETAILS.md): sound, fans, the XL, the face, the LEDs, memory, the engine
  changes, reporting problems.
- [CHANGELOG.md](CHANGELOG.md): what changed in each version (file `VERSION`).

## Licence

GPL v3 or later ([LICENSE](LICENSE)); the engine (GBADoom / PrBoom) GPL v2 or later; CMSIS
headers Apache 2.0. No game data, except what GBADoom ships (the status bar picture and its
extra lumps), unchanged.
