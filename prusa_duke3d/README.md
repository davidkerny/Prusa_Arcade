# prusa_duke3d: Duke Nukem 3D for Prusa printers (scaffold)

**Status 0.0.1: scaffold, the game does not run yet.** The `.bbf` built from here is a board
test: it boots, shows the board, touch and fan state, and echoes knob and touch input. Hold
the knob 10 s to go back to the bootloader.

Plan: next-hack's Duke Nukem 3D port that runs in 256 KB RAM
([MGM240_DukeNukem3D](https://github.com/next-hack/MGM240_DukeNukem3D)) on the xBuddy /
XLBuddy board layer of [prusa_wolf3d](../prusa_wolf3d/). The hard part is storage, not RAM:
the numbers are in [DETAILS.md](DETAILS.md), state and next steps in [HANDOFF.md](HANDOFF.md).

A fan homage, not affiliated with Prusa Research, 3D Realms or Gearbox. Part of
[prusa_arcade](../README.md).

## Printers

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_duke3d-mk4-<version>.bbf` |
| MK3.5, MK3.5S | `prusa_duke3d-mk3.5-<version>.bbf` |
| CORE One | `prusa_duke3d-coreone-<version>.bbf` |
| CORE One L | `prusa_duke3d-coreonel-<version>.bbf` |
| XL | `prusa_duke3d-xl-<version>.bbf` |

Flashing and the way back are the same as prusa_wolf3d's README (appendix broken off,
official `.bbf` on the USB stick to go back). Safety: [SAFETY.md](SAFETY.md).

## Build

```bash
make bbf                               # build/prusa_duke3d-<printer>-<VERSION>.bbf (board test)
make unit-test                         # board logic on a PC
make GRP=path/to/DUKE3D.GRP grp-report # what of the GRP would have to fit in flash
```

Toolchain: arm-none-eabi-gcc (16.2.0 here), Python 3. Two clean builds give byte-identical
`.bbf` files.

## Game data

None in this repository, none in the `.bbf`. The port will take your own `DUKE3D.GRP`
(`make GRP=... bbf`). Tested with the 1.3d shareware GRP from `3dduke13.zip`, SHA-256
`f943d0c2e2a0803a644a2107c81ea897dec87596d9dd1a6a432131ad6f5818d6`.
next-hack's `con_file.h` (compiled GAME.CON) and `tables.h` (TABLES.DAT) were removed from
the vendored source for that reason; the build will generate them from the GRP.

## Licence

Folder: GPL v3 (`LICENSE`). Board code: prusa_doomed's, GPL v3 or later. `engine/`:
next-hack's port, GPL v3 (`engine/LICENSE-next-hack.txt`); the game code in `engine/game/` is
3D Realms' GPL v2-or-later release; the files in `engine/buildengine/` carry Ken Silverman's BUILD
licence notice (`BUILDLIC.TXT`, referenced but not shipped by next-hack or Chocolate Duke3D;
non-commercial use). The same mix every Duke3D source port ships with; see HANDOFF.md.
