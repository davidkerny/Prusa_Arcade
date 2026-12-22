# prusa_carma: Carmageddon for Prusa printers (in development)

**Status 0.0.9 (work in progress): the first game firmware.** One race of the freeware demo, with an
opponent, pedestrians and blood, in a 192x120 view shown at double size. It boots and plays on an
emulated printer board; **nobody has run it on a real printer yet**. Silent so far.

[Dethrace](https://github.com/dethrace-labs/dethrace) (Carmageddon rebuilt in C) with
BRender's original 8-bit software renderer. The printer never loads the game's files: a PC loads the
race on an emulated printer CPU and saves the machine, and the firmware unpacks that and drives on.
State and plan: [HANDOFF.md](HANDOFF.md); decisions and the test plan: [MEETINGS.md](MEETINGS.md);
numbers: [DETAILS.md](DETAILS.md); safety: [SAFETY.md](SAFETY.md).

Carmageddon (1997) wanted a Pentium with 16 MB of RAM. The printer's STM32F427 has 256 KB
and no external RAM, the same squeeze as [prusa_quake](../prusa_quake/) and
[prusa_duke3d](../prusa_duke3d/): read-only data stays in flash, RAM only for what changes.

A fan project, not affiliated with Prusa Research, SCi, Stainless Software or THQ Nordic.
Part of [prusa_arcade](../README.md).

## Playing

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_carma-mk4-0.0.9.bbf` |
| MK3.5, MK3.5S | `prusa_carma-mk3.5-0.0.9.bbf` |
| CORE One | `prusa_carma-coreone-0.0.9.bbf` |
| CORE One L | `prusa_carma-coreonel-0.0.9.bbf` |

Flashing and the way back as the other games: appendix broken off, the `.bbf` on a USB stick, reset
button; the official `.bbf` the same way to go back.

| Control | |
|---|---|
| touchscreen, left part, upper half (hold) | throttle |
| touchscreen, left part, lower half (hold) | brake, then reverse |
| touchscreen, right part, upper half (tap) | recovery: back on the track, costs credits |
| touchscreen, right part, lower half (hold) | repair, costs credits |
| knob turn | steering |
| knob held (under 4 s) | handbrake |
| knob held 4 s | pause menu: continue, restart the race |

The race ends when the time runs out, every opponent is wasted, every pedestrian is dead or the laps are
done; a click starts it again. Killing pedestrians and passing checkpoints adds time.

## The render demo

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_carma-mk4-0.0.9-renderdemo.bbf` |
| MK3.5, MK3.5S | `prusa_carma-mk3.5-0.0.9-renderdemo.bbf` |
| CORE One | `prusa_carma-coreone-0.0.9-renderdemo.bbf` |
| CORE One L | `prusa_carma-coreonel-0.0.9-renderdemo.bbf` |

Each also comes as `...-renderdemo-x87double.bbf`: the same demo with BRender's original
triangle setup arithmetic (emulated x87 in double precision, which the printer's CPU can only
do in software). The default does that setup in single precision (DETAILS.md, Double
precision); the two together show how much that saves on a real printer. 0.0.5's renderer
needs about a third of 0.0.3's instructions per frame for flat, shaded and textured scenes,
half for odd-sized textures and perspective (DETAILS.md, Speed).

`make bbf` builds all of them (no game data needed). No XL for now (Kerny's decision, Dec 2026);
`make bbf-xl` still builds its image. Flashing and the way back as the other games:
appendix broken off, the official `.bbf` on a USB stick to go back. Safety: [SAFETY.md](SAFETY.md).

On the screen: a 256x128 picture, the scene's name, the time BRender took for the frame
("render"), the time to send it to the display ("display"), frames per second, heap and free
stack. Seven scenes change every 120 frames.

| Control | |
|---|---|
| knob turn | next / previous scene |
| knob click | automatic scene change on / off |
| knob held 10 s | restart into the bootloader |
| USB keyboard (xBuddy) | arrows: next / previous scene |

Measured on a printer (0.0.8, Dec 2026): 5.1-16 ms to render a frame, 18.8 ms to push it to
the display, 27-39 fps (DETAILS.md, The render demo on a printer). Numbers from other printers
are still welcome (render/display/fps per scene, and which printer).

## Game data

The game needs the freeware Carmageddon demo (`carmdemo.zip`, linked from Dethrace's README) or
the `DATA/` folder of the full game (for example GOG's Carmageddon Max Pack). While the game is
developed the demo may be kept in this repository as `data/carmdemo.zip`; `make demo-data`
unpacks it.

## Build and test on a PC

```bash
make demo-data-half                # the demo with textures at half size: the firmware's data
make DATA=build/data/carmdemo-half EMU_PYTHON=venv/bin/python snapshot-check game-bbf
                                   # the game's firmware (HANDOFF.md, Resume here): build/*.bbf
make EMU_PYTHON=venv/bin/python boot-test   # ... played on an emulated printer board
make bbf                           # the render demo firmware, both variants (build/*.bbf)
make host                          # the game without a window, 32-bit, sanitizers
make demo-data                     # unpacks data/carmdemo.zip into build/data/carmdemo
make DATA=path/to/carma host-test  # path/to/carma holds DATA/
make render-test demo-test         # BRender scenes, CRC checked; the demo with the printer's heap
make m4-render-test                # the scenes as the printer's code under qemu-arm, doubles counted
make m4-count                      # instructions per frame of that code (renderer speed work)
make arm-probe                     # the whole game's code size and static RAM for the printer's CPU
make unit-test
```

## Licence

GNU GPL v3 ([LICENSE](LICENSE)), as Dethrace (`engine/dethrace/LICENSE`); Dethrace's README
also asks for non-commercial use and use only with assets from an owned copy of Carmageddon,
which this folder follows (nothing sold). BRender: MIT
(`engine/brender/LICENSE`). inih: BSD (`engine/inih/LICENSE.TXT`). Board code: prusa_duke3d's
(prusa_doomed's), GPL v3 or later; TinyUSB: MIT (`third_party/tinyusb/LICENSE`); CMSIS: Apache 2.0
(`third_party/cmsis/LICENSE`).
