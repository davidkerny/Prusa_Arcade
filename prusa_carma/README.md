# prusa_carma: Carmageddon for Prusa printers (in development)

**Status 0.0.1: nothing to flash yet.** [Dethrace](https://github.com/dethrace-labs/dethrace)
(Carmageddon rebuilt in C) with BRender's original 8-bit software renderer builds for a PC
test without a window and for the printer's CPU. The work now is fitting the game into the
printer's 256 KB of RAM: the static part is down from 296 KB to 198 KB, the game data's part
is measured next. State and plan: [HANDOFF.md](HANDOFF.md); numbers: [DETAILS.md](DETAILS.md).

Carmageddon (1997) wanted a Pentium with 16 MB of RAM. The printer's STM32F427 has 256 KB
and no external RAM, the same squeeze as [prusa_quake](../prusa_quake/) and
[prusa_duke3d](../prusa_duke3d/): read-only data stays in flash, RAM only for what changes.

A fan project, not affiliated with Prusa Research, SCi, Stainless Software or THQ Nordic.
Part of [prusa_arcade](../README.md).

## Game data

Not in this repository and never will be. You need the freeware Carmageddon demo
(`carmdemo.zip`, linked from Dethrace's README) or the `DATA/` folder of your own copy of the
game (for example GOG's Carmageddon Max Pack).

## Build and test on a PC

```bash
make host                          # the game without a window, 32-bit, sanitizers
make DATA=path/to/carma host-test  # path/to/carma holds DATA/
make arm-probe                     # code size and static RAM for the printer's CPU
make unit-test
```

## Licence

GNU GPL v3 ([LICENSE](LICENSE)), as Dethrace (`engine/dethrace/LICENSE`); Dethrace's README
also asks for non-commercial use and use only with assets from an owned copy of Carmageddon,
which this folder follows (nothing sold, no game data). BRender: MIT
(`engine/brender/LICENSE`). inih: BSD (`engine/inih/LICENSE.TXT`).
