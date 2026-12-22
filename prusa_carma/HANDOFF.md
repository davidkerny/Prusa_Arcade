# HANDOFF: prusa_carma

Version 0.0.14 (`VERSION`), Dec 2026, an alpha on [Releases](https://github.com/davidkerny/Prusa_Arcade/releases).
Carmageddon (Dethrace engine, BRender software renderer) as a standalone firmware for the xBuddy printers and the
XL. **It runs on real printers**: one race of the freeware demo, 0.0.13 on Kerny's CORE One (19.7 fps, standing still) and
the game on his XL (0.0.11: 12 to 18 fps, with faults that 0.0.12 fixes). 0.0.14 throws out the race's time limit
(MEETINGS.md) and has only been driven on emulated boards; no real MK4 or MK3.5 has seen any of it. Brno has been
waiting for its new main station for a hundred years; we needed two weeks and a Christmas. Read AGENTS.md (rules, layout, commands) and SAFETY.md (claims) too;
DETAILS.md for a number, MEETINGS.md for a decision, HISTORY.md only when a step of 0.0.1-0.0.8 gets reopened.
Digging in there for fun is grave robbing, and the bodies are not even pretty.

## Resume here

**How the firmware works.** The printer never loads the game's files. One ELF
(`build/printer/carma.elf`) has two lives with the same addresses:
1. *The builder*: on a PC, `tools/emu/run.py` runs the ELF on an emulated Cortex-M4 (Unicorn), where it
   loads the demo's race through its menus. What the race will write goes to the printer's RAM, what
   it only reads to the flash data arena, what only loading needs to addresses outside the chip. At
   the race's start the machine is saved (a snapshot). Think of it as knocking somebody out at the exact
   second the party gets good.
2. *The printer*: `tools/printer/build_image.py` puts code, flash data and the packed RAM into a `.bin`;
   `port/xb_boot.c` sets up the board, unpacks the RAM, loads the registers and is in the race. A
   restart is a reset. No menus, no foreplay: trousers down, straight into the race. Reincarnation, only the
   second flat is a lot smaller and has one knob.

What goes where comes from profiles of the PC test (`carmahost`): two scripted drives, eleven random
ones (`--monkey`, `port/host_monkey.c`, which also throws the car at pedestrians and opponents and hands
it power-ups) and six with a purpose (`--play`: every power-up got and lost, the race won in all three ways, the water, an
opponent hunting out of sight), a union of what any of them wrote, entered or freed; and a run that draws every
material once, for the rasterisers. Code: what they entered plus what
that could call (`tools/printer/callees.py`, but for `not_in_race.txt`: network, sound, menus). What only a pointer
leads to must be there as well or have an excuse in `not_called.txt` (`tools/printer/pointers.py`). A jump to
code left out is a bus fault that `port/xb_log.c` turns into "returned 0" (the pause menu shows "no code
N: address"); the printer shits itself, wipes, says "nothing happened, boss" and carries on, which is also how
the štatl runs its roadworks. A write to
a variable or a heap block wrongly taken for read-only is ignored by the flash. Like telling your mate at closing time to go
home: he nods warmly and absolutely nothing changes.

**The whole path** (a fresh container; the check takes 3-5 min on 4 cores, long enough to have a
piss, light up and reconsider every life choice that led you to emulating a printer):

```bash
apt-get install gcc-multilib gcc-arm-none-eabi libnewlib-arm-none-eabi
python3 -m venv /tmp/venv && /tmp/venv/bin/pip install unicorn capstone
make demo-data
make DATA=build/data/carmdemo EMU_PYTHON=/tmp/venv/bin/python snapshot-check   # "misses in all drives: 0"
make game-bbf                                  # build/prusa_carma-<printer>-<version>.bbf
make EMU_PYTHON=/tmp/venv/bin/python boot-test # pictures of the display in build/printer/boot
# the XL: XL=1 on each of the last three
```

The same source gives the same file to the byte in the same folder of the same computer, and nearly the same
elsewhere. Up to 0.0.13 the image held the path of the game's data, like a drunk's address on a slip in his pocket;
now `tools/emu/run.py` tells the game it lives in `/game`, and `build_image.py` throws out whoever remembers more.
Three things still move bytes. All of them are for the next build, as every cure changes the image:
- **The length of the folder's path.** A pointer into the command line stays behind on `main()`'s stack, and that
  stack is in the image: one word, and the checksum over it. Cure: fixed names for `--script`, `--shots` and
  `--alloc-profile` too, not only for `--dir` (`run.py` `main()`, translated back in `Semihost.path()`).
- **The order in which the disk lists a folder.** The game loads `DATA/REG/*` as they come, and what comes first
  lies first: on another file system tens of thousands of bytes move. Cure: sorted names in `run.py`'s `opendir` and
  in `port/os_host.c`, in both at once, because `make_profile.py` knows a block by the number of its allocation.
- **The PC test's code.** `port/host_monkey.c` and `host_probe.c` sit in the ELF's builder half, so a changed test
  is a changed firmware. Hence the `#ifndef __arm__` in `play_chase()`; keeping the plays out of that ELF altogether
  would be better.

| `port/` file | What |
|---|---|
| `xb_boot.c`, `xb_plat.h`, `xb_dispatch.c` | the two lives, unpacking, the jump into the race; the game's calls to its platform |
| `xb_game.c` | the printer's platform: clock, keys, picture, HUD, pause menu, race over |
| `xb_game_io.c` | display (2x, what changed, sent by the DMA's interrupt while the game computes), HUD, touch, knob |
| `xb_heap.c`, `xb_syscalls.c`, `xb_log.c` | the race's allocator; newlib without files; log, error screen, faults |
| `printer_view.c`, `comments.c` | the 192x120 window, what the HUD shows; the commentator's remarks |

**The budgets** (`make snapshot-check` and `build_image.py` print them):

| Flash (0.0.14, MK4) | bytes | RAM | bytes |
|---|---|---|---|
| code | 435 284 | the board | 5 880 |
| constants | 139 248 | the game's static variables | 46 096 |
| static variables a race only reads | 27 656 | the 3D window, 192x120 | 23 040 |
| the race's data (textures, track, cars) | 1 235 588 | blocks made while loading that a race writes | 111 592 |
| the race's RAM, packed | 27 064 | **free for the race's own blocks** (7 920 used, all from the start) | **9 736** |
| **image** (**99 440 free** of 1 965 056) | **1 865 616** | CCM: depth buffer 46 080, stack 19 456 (12 752 used at most) | 65 536 |

The XL has 100 256 B of flash free and 9 720 B for the race. So ~1.8 KB of RAM and ~100 KB of flash are left. The
lottery winnings of 0.0.9 went where lottery winnings go in this town: meat, drink and a red carpet.

## Next steps

1. **Kerny flashes 0.0.14** (CORE One or XL, whichever he has at hand; test plan: MEETINGS.md, 0.0.14): how does it drive
   when nobody is counting, and the pause menu's `fps ... race ... low` line after a few minutes at the wheel. (The investor has got
   his hands dirty and found he likes it. There is no way back to boats.)
2. After that, by what he finds: controls and layout (the scale and interlacing are switches:
   `XGIO_SCALE`, `XGIO_INTERLACE`), speed: the menu's "game, wait, draw" says which of the three to work on. Standing still
   on a real CORE One it is the drawing, 45 of 50 ms.
3. The room is spent (MEETINGS.md, 0.0.10: what it bought and what is left). A second opponent needs ~9 KB
   of RAM more; wait for the frame rate first, no point inviting more guests to a party with one toilet.
4. Sound: the firmware is silent (`S3/` runs without a driver); the other games' speaker code is in
   `platform/xbuddy/audio.c`. Until then pedestrians burst discreetly, like a fart at a funeral that nobody
   will own up to.
5. More races: a snapshot is a race; a second one costs its flash data (~1 MB), so a choice of races
   means one firmware each, or the full game's data in place of the demo's.

## Decisions (Kerny)

- **Pedestrians stay, and running them over must show blood** (Dec 2026). No blood, no love: the investor
  wants his guts, and a paying man gets his guts. The game's gore mode stays on:
  `gProgram_state.sausage_eater_mode` 0 (the harness's `gore_check` stays 0, no
  `-sausage`). Dethrace's "zombie version" would load `BORING.TXT` instead of `PEDESTRN.TXT`,
  the "geb" instead of the "gib" pixelmaps, plain skid materials instead of blood and no
  cursor giblets. Keep: pedestrians (`pedestrn.c`, sprites from the data), their gibs
  (`BurstPedestrian`, `MungePedGibs`, `gPed_gibs`), blood trails from the wheels
  (`BloodyWheels`, `GIBSMEAR` skid marks in `skidmark.c`). (`SmudgeCar` in `spark.c` is not
  blood: soot from the smoke of a burning car.) Fewer pedestrians at a time is fine if RAM
  needs it, none is not. Checked on the PC (Dec 2026): the demo runs in the gore mode
  (`PEDESTRN.TXT`, `BIGGIBS*.PIX`, `GIBSMEAR` read); the PC test's `game` lines count kills,
  frames with gibs in the air, frames with blood trails and with bloody tyres
  (`port/host_probe.c`): `peds.txt` 4 kills, gibs in 317 frames, blood trails in 399, bloody tyres in 194
  (four poor sods, and their insides stay airborne longer than some budget flights: the butchers on Zelný trh
  would refuse to clean that up); `lomem.txt` (the low memory mode, phase C) 1 kill, gibs in 78 frames, blood
  trails in its last 100 (`build/host/<script>-sheet.png` for the pictures; numbers since the
  shared `rand()`, `port/carma_rand.c`: before it, 10 and 5 kills).
- **The XL is in after all** (22 Dec 2026; before that: no XL builds at the start). It was the only printer
  Kerny had at hand, so it got the first alpha test. `make XL=1 ... snapshot-check game-bbf` builds
  `prusa_carma-xl-<version>.bbf` in folders of its own (`build/printer-xl`, `build/snapcheck-xl`): only
  `platform/xbuddy` differs (safe state, fans, buzzer), but every address moves with it, so it needs its own
  snapshot. `make bbf` still leaves the render demo's XL image to `make bbf-xl`. Up to five toolheads,
  and not one of them gets any: the game talks to none.
- **The rear-view mirror can go** (Dec 2026): no second render, no mirror buffers
  (`graphics.c`, `gMirror_on__graphics`). Nobody needs to look back: whatever is behind you is jam.
- **Game data may be kept in the repository while the game is developed** (Dec 2026):
  `data/carmdemo.zip` as downloaded (`data/README.md`). The repository-wide rule in the top
  README (no licensed game data) stays as it is for now; Kerny settles it before the final
  release.

## Cheaper sessions

- Run `snapshot-check` in the background and read only its last lines; judge a drive by its contact
  sheet, not by single pictures. Same as a dating app: if the thumbnails are all
  black, do not zoom in hoping. Less hokna, more škopek.
- One change at a time against the same pictures: a change to what a race reads in collision changes
  the scripted races (judge those by plausibility, not by equal kill counts).
- Before a firmware goes out: `boot-test` as it is, with `--play tools/printer/menu.txt`, with `--monkey` seeds,
  with `--play tools/printer/time_limit.txt --finish clock --restarts 2 --frame-ms 200 --frames 700` (the player
  switches the original time limit and the stripes on, starts again, still has them, runs out of time, starts again,
  presses the reset button: the defaults are back), `--finish laps`, `peds` and `cars` (`--restarts 1`: and once
  more, with the RAM as the first race left it), `--powerups --frames 800`, `--water`, `--chase`, a long one
  (`--endless --frames 2400`) and `--align` (`BOOT_ARGS`); they can run side by side, one per core (a frame takes a
  fifth of a second of processor time, since 0.0.14 stopped hiring a new nightwatchman hundreds of times a frame).
  And `tools/emu/more_drives.py build/data/carmdemo 200 250`: fifty random drives the image has never heard of, 15
  seconds a piece on one core (`--play chase`, `--play water`: hunts and baths instead). Take fresh numbers each
  time; a monkey that has been there before finds nothing new.
- **A test that has never failed is a rumour.** Show it a firmware known to be bad first: the first chase test said "ok" to
  the very bug it was written for (0.0.13, MEETINGS.md).
- **Releases are Kerny's to publish.** A cloud session may push, but GitHub's API answers it 403 when it wants to create a
  release (tried with 0.0.13). So hand over the five `.bbf` of `make game-bbf` (four) and `make XL=1 game-bbf` (one), the
  text, and the form filled in: `https://github.com/davidkerny/Prusa_Arcade/releases/new?tag=...&title=...&prerelease=1&body=...`.
  First compare the images inside with the ones that were tested (`cmp`; the `.bbf` header is 576 B). The CEO builds,
  tests and types; the ribbon is cut by the investor, as is the custom with investors.
- A miss in the check or the boot test names the variable or function; the cure is mostly another
  random drive (`MONKEYS="1 2 ... 12"`), that is, more drunk monkeys at the wheel, the proven D1 method; an
  entry in `tools/printer/printer_code.txt` or `printer_ram.txt`; for heap blocks a rule by kind
  (`carma_snapshot_rules()`, `port/host_probe.c`).
- Variables nobody set: `make HOST=build/pattern/host CARMA_DEFS="$(make -s print-printer-defs)
  -ftrivial-auto-var-init=pattern" build/pattern/host/carmahost` fills them with rubbish; the same drive must log the same
  as in the build without it (`sed` the addresses out). Before 0.0.13's collision fixes 5 of 9 drives went elsewhere with
  the rubbish, now 0 of 38. The bug that sent two cars off at 1.7e11 m/s was one of those.
- Measuring aids: `-DCARMA_PREP_STATS` (prepared models), `-DCARMA_PIX_STATS` (pixelmaps),
  `-DCARMA_SCRATCH_STATS`, `carma_mem_seq()` (a pointer's block), `libreach.py --check`, the `pedfields`
  lines (which bytes of an array a race changes), `EMU_COUNT=1001-1010 ... emu-test` (instructions a frame).

## Where things are

| What | Where |
|---|---|
| Our engine edits | `grep -rn PRUSA_CARMA engine` |
| Allocation hook | `engine/dethrace/DETHRACE/common/drmem.c` `DRStdlibAllocate`, `engine/brender/core/std/stdmem.c` |
| Screens and depth buffer | `engine/dethrace/DETHRACE/pc-all/allsys.c` `PDAllocateScreenAndBack`, `common/graphics.c`, `common/init.c` |
| Track loading / rendering | `common/world.c` `LoadTrack`, `common/brucetrk.c` |
| Cars, crush | `common/car.c`, `common/crush.c`, `common/loading.c` `LoadCar` |
| Main loop | `common/mainloop.c`, `common/structur.c` `DoProgram` |
| Rasteriser selection, statistics | `engine/brender/drivers/pentprim/match.c` |
| Span loops (plain C: `CARMA_C_SPANS`; locals: `X86_LOCAL_REGS`) | `pentprim/zb8.c`, `zb8p2*.c`, `fti8_piz.c`, `zb8awtm.c`, `fti8pizp.c`; helpers `pentprim/common.h`; `x86emu/include/x86emu.h` |
| Triangle setup (float C: `CARMA_C_SETUP`) | `pentprim/fpsetup.c` `SETUP_FLOAT`, `SETUP_FLOAT_PARAM`; `pfpsetup.c` (perspective, emulated) |
| Instruction counts (M4) | `tools/render_test/m4_count.py`, `make m4-count` |
| Renderer state size | `engine/brender/drivers/softrend/state.h` (`MAX_STATE_STACK`, `MAX_STATE_LIGHTS`) |
| What a frame does: `RenderAFrame()`, the wait for the display | `common/graphics.c`, `carma_screen_wait()` |
| Compact track models (no planes, normals, 16-bit positions, byte indices) | `brender/core/v1db/prepmesh.c` `BrModelCompactPrepared`, `core/fw/ddi/formats.h` `CARMA_GROUPF_*` |
| Resource headers apart | `brender/core/fw/resource.c` (`CARMA_RES_APART`) |
| Flash data laid out again | `tools/emu/pack_flash.py`, `linkgraph.py` |
| Demo firmware | `port/xb_demo.c` (printer), `port/demo_scene.c` (scene), `platform/xbuddy/xbuddy.ld` |
| Low memory mode | `grep -n gAusterity_mode engine/dethrace/DETHRACE/common/*.c`; `-lomem` sets `gAustere_override` (`pc-all/allsys.c`) |
| Write tracking, game probe | `port/mem_track.c` (`CARMA_WRITE_TRACK`), `tools/host_test/write_report.py`; `port/host_probe.c` |
| BRender caches written per draw | `drivers/softrend/v1model.c` (`RendererStateSave` after each group), `sstate.c` `StateCopyToStored`, `pentprim/pstate.c` `partSet` |

## Environment (cloud session)

```bash
apt-get install gcc-multilib gcc-arm-none-eabi libnewlib-arm-none-eabi \
    gcc-arm-linux-gnueabihf libc6-dev-armhf-cross qemu-user
```

Ubuntu 24.04: arm-none-eabi-gcc 13.2.1 (the other games used 16.2.0; nothing here depends on
it), qemu-arm 8.2 (no TCG plugins in Ubuntu's build: `make m4-count` counts instructions from
its `-d in_asm,exec,nochain` log instead, streamed, never stored: it is gigabytes). Store it once and your
disk is as full as the Prýgl in August, and smells about the same. valgrind
(callgrind) works on the 32-bit PC builds for profiles; memcheck would need `libc6-dbg:i386`. On Ubuntu
`gcc-multilib` and `gcc-arm-linux-gnueabihf` conflict: installing the second removes the first
and its `/usr/include/asm` link; the Makefile then adds `-idirafter /usr/include/x86_64-linux-gnu`
to the 32-bit flags (gcc-13-multilib and libc6-dev-i386 stay). Pillow for the
contact sheets is preinstalled. Don't put `rm` in a shell command the session's safety check
can't parse (it blocked heredocs that only contained the Makefile's `clean` text): edit
files with the editor tool instead. The poor check sees those two letters, assumes you are about to wipe the
štatl off the map and soils itself.

## Open questions

- Licence: Dethrace's LICENSE is GPL v3, its README adds "non-commercial use only" and "only
  with assets from an owned copy of Carmageddon". Nothing is sold. Game data in the repository
  and in Releases: Kerny decides before the final release (Decisions). Until then nobody sells a thing; we do
  this purely for čurina, like men who reverse into bollards for the noise.
- The 3D window size: decide in phase E with the demo's numbers.
