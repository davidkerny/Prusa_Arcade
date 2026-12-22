# prusa_carma: Carmageddon for Prusa printers (in development)

**Status 0.0.14 (alpha): it runs on real printers, a CORE One and an XL, with a shitload of blood.** One race of the
freeware demo, with an opponent, pedestrians, puddles, spurts and a commentator without manners, in a
192x120 view shown at double size. And **no time limit**: neither the demo's 4 minutes nor the race's own 45 seconds,
you may stay till everybody is dead or till somebody needs the printer for printing. **0.0.13 shows 19.7 fps on a real
CORE One**, standing still; 0.0.11 did 12 to 18 on a real XL and dropped dead in the second minute, which around here
still counts as a decent performance, and which has been fixed since. **No real MK4 or MK3.5 has tried any of it yet**,
and 0.0.14 itself has only been driven on emulated boards so far. Silent, too. You flatten a granny and she goes
without a peep, as if somebody had already held a pillow over her.

**Download:** the `.bbf` for your printer is on the [Releases](https://github.com/davidkerny/Prusa_Arcade/releases) page.

<p align="center">
  <a href="../images/carma_coreone_race.jpg"><img src="../images/carma_coreone_race.jpg" width="70%" alt="The player's red car on the pavement with two tracks of blood from its tyres, on a Prusa CORE One"></a>
</p>

*0.0.13 on CORE One: one pedestrian down, 183 to go. The red car is yours. The two red lines on the pavement used to
belong to somebody else.*

<p align="center">
  <a href="../images/carma_xl_start.jpg"><img src="../images/carma_xl_start.jpg" width="32%" alt="The countdown, seen from above, on a Prusa XL"></a>
  <a href="../images/carma_xl_race.jpg"><img src="../images/carma_xl_race.jpg" width="32%" alt="The start of the race on a Prusa XL"></a>
  <a href="../images/carma_xl_over.jpg"><img src="../images/carma_xl_over.jpg" width="32%" alt="Race over, out of time, 0 of 184 pedestrians"></a>
</p>

*0.0.11 on XL. Right: out of time, 0 of 184 pedestrians. The most peaceful drive Carmageddon has seen
since 1997, and it was the driver's day off.*

[Dethrace](https://github.com/dethrace-labs/dethrace) (Carmageddon rebuilt in C) with
BRender's original 8-bit software renderer. The printer never loads the game's files: a PC loads the
race on an emulated printer CPU and saves the machine, and the firmware unpacks that and drives on. In other
words we drive the poor sod into a coma on a PC, post the body into a printer and slap it awake in mid-race.
The mummies under the Capuchins would love that service; their lot never got up again.
State and plan: [HANDOFF.md](HANDOFF.md); decisions and the test plan: [MEETINGS.md](MEETINGS.md);
numbers: [DETAILS.md](DETAILS.md); safety: [SAFETY.md](SAFETY.md). Fair warning: these docs talk like a Brno
tram mechanic who has just shut his bollocks in a šalina door, so if words like "arse" upset you, piss off to
the official manual. If you do not gómat a word, there is a glossary at the bottom.

Carmageddon (1997) wanted a Pentium with 16 MB of RAM. The printer's STM32F427 has 256 KB
and no external RAM, the same squeeze as [prusa_quake](../prusa_quake/) and
[prusa_duke3d](../prusa_duke3d/): read-only data stays in flash, RAM only for what changes. It is like getting
a Zetor up your own arse: whatever never moves waits outside in flash, only the wriggling bits go in, and you
still walk funny afterwards.

A fan project, not affiliated with Prusa Research, SCi, Stainless Software or THQ Nordic. None of them asked
for this abortion of a good idea, and neither did your printer.
Part of [prusa_arcade](../README.md).

## Playing

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_carma-mk4-0.0.14.bbf` |
| MK3.5, MK3.5S | `prusa_carma-mk3.5-0.0.14.bbf` |
| CORE One | `prusa_carma-coreone-0.0.14.bbf` |
| CORE One L | `prusa_carma-coreonel-0.0.14.bbf` |
| XL (any number of toolheads) | `prusa_carma-xl-0.0.14.bbf` |

The XL has a different board and a program of its own. Its file goes into an XL and nowhere else, the others
never into an XL. Sticking it in the wrong hole is how half the paternity suits at the Brno court begin.

Flashing and the way back as the other games: appendix broken off, the `.bbf` on a USB stick, reset
button; the official `.bbf` the same way to go back. (The printer's appendix. If there is blood and an
ambulance, you broke off the wrong one.)

| Control | |
|---|---|
| touchscreen, left part, upper half (hold) | throttle |
| touchscreen, left part, lower half (hold) | brake, then reverse |
| touchscreen, right part, upper half (tap) | recovery: back on the track, costs credits |
| touchscreen, right part, lower half (hold) | repair, costs credits |
| knob turn | steering |
| knob held (under 4 s) | handbrake |
| knob held 4 s | pause menu: continue, restart the race, time limit (none or the original), whole or striped (faster) picture |

The race ends when the opponent is wasted, all 184 pedestrians are dead or the lap (5 checkpoints) is done; a click
starts it again. Finishing the lap like a decent citizen is technically possible, the way it is technically possible
to leave a Brno pub after one beer. **Time is no reason to stop**: the clock on top counts up and shows how long you
have been at it. Whoever misses 1997 switches the original limit on in the pause menu: 45 seconds, 20 more for each
dead pedestrian and up to 90 for ramming the opponent. Every corpse buys you extra life, a pension scheme the štatl
has been eyeing with real interest. What you choose in the menu should still be there in the next race (the emulated
printers agree, nobody has asked a real bootloader yet); the reset button and the power switch bring the defaults
back.

## The render demo

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_carma-mk4-0.0.14-renderdemo.bbf` |
| MK3.5, MK3.5S | `prusa_carma-mk3.5-0.0.14-renderdemo.bbf` |
| CORE One | `prusa_carma-coreone-0.0.14-renderdemo.bbf` |
| CORE One L | `prusa_carma-coreonel-0.0.14-renderdemo.bbf` |

Each also comes as `...-renderdemo-x87double.bbf`: the same demo with BRender's original
triangle setup arithmetic (emulated x87 in double precision, which the printer's CPU can only
do in software). It manages, sweating and whining like a cajzl who has been asked to pay for his own round.
The default does that setup in single precision (DETAILS.md, Double
precision); the two together show how much that saves on a real printer. 0.0.5's renderer
needs about a third of 0.0.3's instructions per frame for flat, shaded and textured scenes,
half for odd-sized textures and perspective (DETAILS.md, Speed).

`make bbf` builds all of them (no game data needed). The XL's demo is a separate
`make bbf-xl`. Flashing and the way back as the other games:
appendix broken off, the official `.bbf` on a USB stick to go back. Safety: [SAFETY.md](SAFETY.md).

On the screen: a 256x128 picture, the scene's name, the time BRender took for the frame
("render"), the time to send it to the display ("display"), frames per second, heap and free
stack. Seven scenes change every 120 frames. It is a peep show for perverts who get a stiffy from frame times.
No touching, only the knob.

| Control | |
|---|---|
| knob turn | next / previous scene |
| knob click | automatic scene change on / off |
| knob held 10 s | restart into the bootloader |
| USB keyboard (xBuddy) | arrows: next / previous scene |

Measured on a printer (0.0.8, Dec 2026): 5.1-16 ms to render a frame, 18.8 ms to push it to
the display, 27-39 fps (DETAILS.md, The render demo on a printer). So shoving the picture at the display takes
longer than drawing the bloody thing: three minutes of passion and a quarter of an hour looking for your other
sock. Numbers from other printers are still welcome (render/display/fps per scene, and which printer).

## Game data

The game needs the freeware Carmageddon demo (`carmdemo.zip`, linked from Dethrace's README) or
the `DATA/` folder of the full game (for example GOG's Carmageddon Max Pack). While the game is
developed the demo may be kept in this repository as `data/carmdemo.zip`; `make demo-data`
unpacks it. We did not čórnout anything, the demo is free. The only thing this project steals is your evenings. 
Well, that, any sex life you had left, and eventually your marriage.

## Build and test on a PC

The spells, in roughly the order a broken man types them at three in the morning, when the last night bus has
left him behind and there is nothing else to fondle:

```bash
make demo-data                     # the demo, unpacked: the firmware's data
make DATA=build/data/carmdemo EMU_PYTHON=venv/bin/python snapshot-check game-bbf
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
which this folder follows (nothing sold). In štatl terms: nobody makes a crown out of this, the same business
model as peeing off the Špilas walls. BRender: MIT (`engine/brender/LICENSE`). inih: BSD
(`engine/inih/LICENSE.TXT`). Board code: prusa_duke3d's (prusa_doomed's), GPL v3 or later; TinyUSB: MIT
(`third_party/tinyusb/LICENSE`); CMSIS: Apache 2.0 (`third_party/cmsis/LICENSE`).

## Hantec for cajzli

For cajzli, who need subtitles in their own country. Dry definition first, the honest one after.

| Word | What |
|---|---|
| cajzl | a Praguer; that's you, or close enough |
| šalina | tram; a sweaty tin can full of other people's armpits, on rails |
| štatl | Brno city centre; everywhere else is a clerical error |
| Prýgl | the Brno reservoir; green soup you fall into and climb out of with a new skin disease |
| hokna | work; the thing that happens between two beers if you are careless |
| škopek | beer, glass included; the unit of time, truth and bladder damage |
| love | money; this project makes none, in either sense |
| betálné | great, excellent; said of goulash, a firmware build, or clean results from the clap clinic |
| čurina | fun; the only wages paid here |
| gómat | to get it, understand; if you don't, read it again, you muppet |
| rožnout | to switch on: a light, a printer, never your partner after this many hours of firmware |
| zoncna | the sun; a thing developers have heard rumours about |
