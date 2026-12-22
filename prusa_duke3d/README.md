# prusa_duke3d: Duke Nukem 3D for Prusa printers

**Status 0.2.0: playable build of E1L1** (Hollywood Holocaust) from your own `DUKE3D.GRP`,
built into the firmware. **Runs on a printer at fairly playable frame rates. Best played with
a USB mouse and keyboard through a USB hub** on the USB-A port (MK3.5, MK3.9, MK4, CORE One;
no USB on the XL yet); the touch screen and the knob work too, less comfortably. On a PC and under
qemu-arm it plays from the menus to the level's end; limits below. It also runs on the XL
(Dec 2026), with red and blue swapped:

<p align="center"><a href="../images/duke3d_xl.jpg"><img src="../images/duke3d_xl.jpg" width="60%" alt="Duke Nukem 3D on a Prusa XL, red and blue swapped"></a></p>

next-hack's Duke Nukem 3D port that runs in 256 KB RAM
([MGM240_DukeNukem3D](https://github.com/next-hack/MGM240_DukeNukem3D)) on the xBuddy /
XLBuddy board layer of [prusa_wolf3d](../prusa_wolf3d/). Numbers in [DETAILS.md](DETAILS.md),
state and next steps in [HANDOFF.md](HANDOFF.md).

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

## Controls

Recommended: a USB mouse and keyboard through a USB hub (tested on a printer). Touch and knob
alone are enough to play, less comfortably.

| | Game | Menus |
|---|---|---|
| touch, left half, top / bottom | walk forward / backward | |
| touch, left half, top: double tap | jump forward (held: swim / fly up) | |
| touch, right half, tap | next weapon | |
| mouse, left / right | turn (360 degrees in about 10 cm at 800 dpi) | |
| mouse, forward / back | | up / down |
| mouse, left button | fire | select |
| mouse, right button | open / use (doors, switches, the level's exit) | back |
| mouse, middle button (held) | crouch (vents; swim / fly down) | |
| mouse, wheel | previous / next weapon | up / down |
| mouse, side buttons | use / next inventory item | |
| knob turn | turn (6 degrees per detent) | up / down |
| knob click | fire and open / use (dead: restart) | select |
| knob held 1 s | menu | back |
| knob held 10 s | restart into the bootloader | |

USB keyboard: W / S or arrows up / down walk, A / D strafe, arrows left / right turn, space
jump, C or left Ctrl crouch, E open / use, right Ctrl fire, `'` / `;` next / previous weapon,
Enter use the inventory item, `]` next item, Tab map, Esc menu, Shift walk slowly. In menus:
arrows, Enter or space select, Esc back.

Always run is on. Main menu > QUIT restarts into the bootloader too. Mouse and keyboard work
through a USB hub as well (one hub, three devices); plugged in before or while the game
runs. Over-current on the USB port switches it off and stops on an error screen, as
the official firmware does.

## Limits (0.2.0)

- One level, E1L1: its exit starts E1L1 again.
- Silent: no sound effects, no music.
- XL: no USB mouse or keyboard yet (its port has other pins); knob and touch only, so no
  crouch or strafe there. The same with the knob alone on the other printers.
- XL: red and blue are swapped (skin, fire and the health digits are blue in the first photo);
  cause not found yet, not known whether the other printers do it too (HANDOFF.md).
- Mice run in the boot protocol (as a PC's BIOS uses them): buttons and movement work on
  every mouse, the wheel and the side buttons on most.
- Nothing is saved (the firmware never writes flash): SAVE GAME, LOAD GAME and SAVE OPTIONS
  are greyed out, a death restarts the level. MULTIPLAYER is greyed out (no radio).
- Left out to fit the flash: some rotations of the enemies (they show their front view),
  most of Duke's own sprites (holoduke, mirrors), two sky panels, a few effects, the 3D Realms
  logo, the help and info screens.
- The player sometimes stays crouched until a key or a right click stands him up (first
  printer report; cause not confirmed, leads in HANDOFF.md).
- Frame rate not measured; fairly playable on a printer (0.2.0 report). The picture is
  320x240 in the middle of the 480x320 display (larger: see DETAILS.md, Resolution).

## Build

```bash
make GRP=path/to/DUKE3D.GRP bbf        # build/prusa_duke3d-<printer>-<VERSION>.bbf
make GRP=path/to/DUKE3D.GRP host-test  # the engine on a PC: walk, level end, death, sector tour, quit, knob, weapons, mouse, keyboard, jump
make unit-test                         # board logic on a PC
make GRP=path/to/DUKE3D.GRP grp-report # what the GRP holds
```

Toolchain: arm-none-eabi-gcc (13.2.1 here), Python 3, qemu-arm-static (records next-hack's
flash cache, then plays the game in the printer's verify mode), gcc with ASan/UBSan for
`host-test`. Two clean builds give byte-identical `.bbf` files.

## Game data

None in this repository. `make GRP=... bbf` packs what E1L1 needs from your own
`DUKE3D.GRP` into the `.bbf`, so the `.bbf` files hold game data and are not in git either.
Tested with the 1.3d shareware GRP from `3dduke13.zip`, SHA-256
`f943d0c2e2a0803a644a2107c81ea897dec87596d9dd1a6a432131ad6f5818d6`.
next-hack's `con_file.h` (compiled GAME.CON) and `tables.h` (TABLES.DAT) were removed from
the vendored source for that reason; the build generates them from the GRP.

## Licence

Folder: GPL v3 (`LICENSE`). Board code: prusa_doomed's, GPL v3 or later. `engine/`:
next-hack's port, GPL v3 (`engine/LICENSE-next-hack.txt`); the game code in `engine/game/` is
3D Realms' GPL v2-or-later release; the files in `engine/buildengine/` carry Ken Silverman's BUILD
licence notice (`BUILDLIC.TXT`, referenced but not shipped by next-hack or Chocolate Duke3D;
non-commercial use). The same mix every Duke3D source port ships with; see HANDOFF.md.
`third_party/tinyusb`: TinyUSB, MIT.
