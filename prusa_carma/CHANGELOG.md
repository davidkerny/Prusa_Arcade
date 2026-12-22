# Changelog

## 0.0.14 (Dec 2026, alpha): take your time

- **No time limit.** After the demo's 4 minutes the race's own clock had to go: 45 seconds at the start and 20 more for a
  corpse, "hrozne kratky" (Kerny, who by then had raced on a real CORE One). The clock counts up now and shows how long
  you have been at it. The pause menu has the original limit for whoever wants to be shouted at (*Time limit: none* /
  *original*; `carma_no_time_limit`, `CheckTimer()` in `mainloop.c`).
- Without the limit a barrel with time in it pays credits, 15 a second, as the game does for the seconds left after a win.
- **The pause menu's choices survive a restart**, time limit and picture. A restart is a chip reset, so they travel in the
  RAM, a hundred and eighty kilobytes of copies, in case the bootloader wipes its boots on some of them (`restart()`,
  `read_kept()` in `port/xb_game.c`). Reset button or power switch: defaults. Proven on the emulated boards; what a real
  bootloader leaves of it, Kerny will see.
- **Honest speeds.** Whoever opens the menu has just stood on the handbrake for 4 seconds, so what it showed was the
  top speed of a parked car. Now: `fps` (the last 32 frames, as before), `race` (all of them), `low` (the slowest
  32), and `game`, `wait`, `draw` over the whole race. Switching the picture starts them again, or nobody could
  compare the two. The box at the end of a race has its time and these fps. The version sits in the menu's title.
- The clock goes on after 99:59.9, as 100:00 and so on up to 9999:59.
- **No address in the firmware's pockets.** The path of the game's data on the PC that built it was in the image,
  twice; `tools/emu/run.py` now tells the game it lives in `/game`, and `build_image.py` refuses an image that knows
  better. (How long that path is still moves one word of the image, and how the disk sorts its files moves more:
  HANDOFF.md, for the next build.)
- Behind the result of a striped race stands one picture, not two halves of two.
- Tests: `boot_test.py --restarts N` starts the emulated printer again with the RAM the last race left behind,
  messed up in places as by a bootloader, and checks that the menu's choices are still there; `--finish clock` with
  `tools/printer/time_limit.txt` switches the original limit on, restarts, runs out of it, races again and presses
  the reset button, after which the defaults must be back. Every run checks that a race starts without a limit.
  `carmahost --no-time-limit` for the PC, in a build with the printer's switches (`build/snapcheck/host/carmahost`
  is one). A frame that never ends is now counted in the test's own processor time (on a busy PC a good firmware was
  pronounced dead), and by one watchdog for the whole run: Unicorn's own limit starts a thread at every start of the
  emulator, hundreds of times a frame, and without it the board test takes a third of the time. `not_called.txt`
  knows BRender's tables of file readers.
- README: checkpoints pay credits, they never added any time. The CORE One's first numbers: MEETINGS.md.

## 0.0.13 (Dec 2026, alpha): nobody rings last orders

- **No time limit of the demo.** The freeware demo threw everybody out after 4 minutes with DEMO OVER, whatever
  the clock said. Kerny's verdict: no such cypoviny in his version (`harness_game_config.demo_timeout` is 0 in
  the engine's `harness.c`). A race now ends the way it did in 1997: out of time, laps done, everybody dead, or
  the opponent in bits.
- **Things that silently did not happen, now do.** The image holds only the code that some test drive ran into, and
  what it calls by name. Code called through a pointer that no drive had met was simply not there; the printer
  shrugged and drove on. Found by winning the race on purpose, which nobody had tried before:
  - the **oil puddle under a wreck** was invisible (its rasteriser was missing). A wreck without a puddle is
    like a pub toilet without one: suspicious;
  - **two power-ups never wore off**: "Underwater ability!" and "Vesuvian corpses!" are good for 2 minutes and lasted till
    the race was over. Dead pedestrians went on erupting like the toilets behind Zelňák on a Saturday;
  - textures of a size no drive had looked at would have stayed holes: all the sizes of all the kinds the race
    uses are in now, 7.6 KB more flash.
- **It splashes.** Where a car hits the water the game hangs up to 32 splashes into the scene, and in every firmware so far
  they lay in flash, where nobody can hang anything. No splash, and whatever came after them in the same list was gone
  from the picture too: a car, a pedestrian. Now 12 of them live in RAM (`CARMA_SPLASHES`, port/carma_tune.h, 0.5 KB;
  a car makes about ten).
- **An opponent's blackout, vintage 1997.** An opponent who hunts you from 45 to 50 units away, too far to be seen and near enough
  to see you, drove to the end of his line of sight, asked for the section behind it and got number -1. On a PC the game calls
  its debugger there and is dead; the printer has no debugger, so he took the bootloader for a map and slid off through the
  houses. Found by random driver no. 107 (its škopek: MEETINGS.md). Fixed in `oppoproc.c`, with a guard for every other section
  that does not exist. Should the engine call its debugger again, the pause menu counts it, like missing code.
- **Cars no longer leave the solar system.** Two ways to do it, both in `car.c`, both gone:
  - an edge of one car through the other's roof and floor: `GetBoundsEdge()` set one coordinate of the contact point and left
    two to the stack, and the cars parted at 1.7e11 m/s. It now takes the box's nearest point. The same for contact points that
    `LineBoxColl()` never set (`AddEdgeCollPoints()`), and for friction against a force of zero, which was 0/0 in the car's spin;
  - a bumper wedged between two almost parallel faces: forces in the millions, the car off at 4 km/s. Such contacts do without
    one of their points now (`PointsFight()`; DETAILS.md, Collisions).

  And whatever still gets a car over 500 m/s or 32 turns a second makes it stand still (`TameCar()`).
- **The check for the next ones**: `tools/printer/pointers.py`, in every `snapshot-check`: each pointer in the
  image that leads to code outside it needs a reason in `tools/printer/not_called.txt`, or the build fails. There
  were 1 231; 953 are left, every one with its excuse in writing, which is more than the magistrát manages.
- **New drives for the profile** (`carmahost --play`): one that gets, uses and loses every one of the 46 power-ups,
  three that win the race (laps, pedestrians, opponent), one that keeps falling into the water, and one with an opponent that
  hunts without ever being seen. And a run that draws each of the race's 298 materials once (`--draw-materials`). Random
  driver 107 joined the standing crew.
- **`tools/emu/more_drives.py`**: random drivers the image was not made with (or, with `--play`, one of the drives above with
  other dice), and what they needed that it does not have: code, variables, heap blocks, memory. Every random drive also stops now when a car's place, speed or spin is no longer a number.
- `boot_test.py`: `--finish laps|peds|cars` wins the race on the emulated printer, `--powerups` goes through the whole
  list there, `--water` throws the cars in, `--chase` sends the unseen opponent after you and then to places that do not
  exist; a race that ends with DEMO OVER fails, and so does any call of code that is not in the image.
- `snapshot_check.sh` no longer calls a finished step a failed one when Linux runs out of process numbers and
  starts again from the bottom.

## 0.0.12 (Dec 2026, work in progress): what Kerny's thumb found out

Everything here comes from the first drive on a real printer (MEETINGS.md, 0.0.11).

- **The red screen after a minute or two is fixed.** Two blocks of the race's 10 KB heap grew now and then
  while driving: BRender's scratch buffer (4 356, later up to 4 468 B) and the car's shadow (320, up to
  2 092 B). Whenever the shadow got fat first, the hole left by the old scratch buffer was 100 B too short for
  the new one, and the game lay down and died with half of its RAM free. Like the parking in Veveří: plenty of
  room in total, none of it where your arse is. Both, and the drug palette, now get their biggest size right
  at the start (`carma_race_reserve()`, `port/printer_view.c`); after that a race allocates nothing.
- **The throttle holds as long as the thumb does.** The touch controller may stay silent about a finger that
  keeps still, and we took 0.5 s of silence for a lifted one. Now a finger is down until the controller says
  it is up, as in the official firmware.
- **Whole pictures instead of the stripes.** Of each row only the part between its first and its last changed
  piece of 48 pixels goes out. *Picture: striped, faster* in the pause menu brings the old way back to compare.
- **A recovery no longer freezes the race for a second** (the fades of the palette are gone in a race).
- **The red screen says why.** The reason used to go into a variable that lives in flash on the printer.
- **The pause menu** shows where a frame's time goes (game, waiting for the display, drawing) and what the
  touch controller was up to: photograph it, it is worth more than any compliment.
- `tools/host_test/race_heap.py`, in every `snapshot-check`: all the PC's drives through a model of the printer's
  race heap. Refuses a drive that would run out, or that still allocates after its first seconds.
- `boot_test.py --endless`: the clock never runs out, with the race's heap printed on the way.

## 0.0.11 (Dec 2026, work in progress): more marks on the road

- **The XL** (`make XL=1 ...`, `prusa_carma-xl-0.0.11.bbf`): the game for the XLBuddy board, because an XL is
  what stands in Kerny's room. Same race, same blood, a program of its own. New in `boot_test.py`: `--xl BOM`,
  an emulated XLBuddy of any revision that fails when any pin outside a short list is switched, so the
  toolheads and the bed sleep through it all like a husband in Bohunice.
- `boot_test.py`: the emulated clock now runs in a loop that does nothing but look at it. The game's fade
  during a recovery is one, and without this the test reported a hang the printer does not have. Whoever
  has waited for the last 1 to Bystrc knows the feeling.
- **56 marks on the road** instead of 40 (128 B each): the random drivers had up to 39 of the 40 bloody at
  once, now up to 45. Brno's road maintenance has never laid so much red in one go.
- Random driver 44 is in the standing crew of `snapshot-check` (its bonus, MEETINGS.md 0.0.10).
- `snapshot-check`: the intermediate ELF, which still drags along 11 KB of variables no race reaches, no longer
  fitted the chip's RAM while loading. It never goes near a printer, so it gets 32 KB more in the emulator
  (`__spare_ram`: `tools/printer/printer.ld`, `tools/emu/run.py`). The printer's own ELF has 0 of that.

## 0.0.10 (Dec 2026, work in progress): blood, and a shitload of it

- **Blood** (`CARMA_BLOOD`): a run-over pedestrian now sprays (`BloodSpurt()` in `spark.c`: drops are the
  game's sparks in red, so they cost no RAM), leaves a puddle and two drops thrown the way the car went
  (`BloodSplat()` in `skidmark.c`), bursts into up to 20 pieces instead of 15, 40 in the air at once
  instead of 30, for 3 s instead of 2, and the pieces drip. The tyres carry it three times as far. A dead
  Moravian holds five litres; we now show about nine.
- **Blood on the display's frame** (`gore_splash()` in `port/xb_game_io.c`): every kill spatters the black
  margins beside the picture and it stays there till the race ends. No cost a frame, nobody wipes.
- **40 marks on the road** instead of 12, **1 pedestrian in 3** instead of 4 (184 instead of 135).
- **A commentator** (`port/comments.c`): the printer has no prat cam, so its events get a remark in the
  message line: kills, crashes, wrecks, power-ups, the roof, the last ten seconds. It keeps its gob shut
  while the game itself has something to say. What the game says within one frame now goes in one line.
- **Textures at full size**: it was 243 KB, not the three times as much we had moaned about.
- RAM for all that: one model shared by all skid marks and one by all oil spills, the power-ups' table in
  flash (only what changes stays in RAM), actors of 92 bytes instead of 100.
- **Fixed in the engine, both straight over the stack**: `GetPlaneNormal()` and `GetBoundsEdge()` (`car.c`)
  wrote a vector's fourth or minus first coordinate when a car's corner sat inside a box. Found by random
  drivers 6 and 44; their bonus is in the minutes (MEETINGS.md).
- **Fixed in the PC test**: the random driver's jumps round the track never happened, because the physics
  put the car straight back (`put_car()` in `port/host_monkey.c`). So 0.0.9 knows the start of the track and
  little else. Now they do; new: `--massacre N` throws the car at a pedestrian every N frames.

## 0.0.9 (Dec 2026, work in progress): the first game firmware

- **The game's firmware** (`make snapshot-check game-bbf`): one ELF is both the snapshot builder (on an
  emulated M4) and the printer's program (`port/xb_boot.c`, `xb_plat.h`, `xb_dispatch.c`, `xb_heap.c`,
  `xb_syscalls.c`, `xb_log.c`, `xb_game.c`; `tools/printer/printer.ld`); `tools/printer/build_image.py` packs
  code, flash data and the race's RAM (LZ4 blocks with checksums); the printer unpacks and jumps into
  the race. After eight versions of foreplay, the thing finally goes in.
- `make boot-test` (`tools/printer/boot_test.py`): the finished image on an emulated xBuddy (display,
  touch, knob, interrupts): pictures, scripted and random players, forbidden registers and pins, stack,
  writes to flash, missing code, `--align` for unaligned accesses that fault only on the chip.
- Display (`port/xb_game_io.c`): 192x120 at 2x, every other row a frame, sent by the DMA's interrupt
  while the game computes; own HUD, message lines, pause menu, race-over screen, touch pedals, knob.
- RAM: BRender's 24-byte resource headers exist only while a race loads (`CARMA_RES_APART`) and the
  gibs share a model (`CARMA_ONE_GIB_MODEL`): -33 KB of RAM, -100 KB of flash. Thirty flying lumps of one poor
  bastard now share a single model: communism works, but only for offal.
- Flash: the track's compacted models without planes (worked out when needed), without normals and UVs
  nobody reads, vertices welded again, byte indices, short group records (`CARMA_COMPACT_*`):
  716 -> 342 KB of prepared models; the flash data laid out again with only what the race reaches and
  equal blocks once (`tools/emu/pack_flash.py`): -276 KB; variables, constants and strings no race
  reaches out of the image (`tools/emu/unused.py`): -141 KB.
- `carmahost --monkey SEED`: a random driver that also meets pedestrians, opponents, checkpoints,
  power-ups, water and broken parts; the profiles are the union of two scripted and nine random drives.
  The image has the code they entered and what that could call (`tools/printer/callees.py`); a call to
  other code returns 0 on the printer instead of a crash.
- Fixed in the engine (each a fault or overwritten variables on the printer, where only the window's
  192x120 pixels exist): smoke read the depth beside the pixels it drew (`SmokeLine()`); a puff ending
  right at the top edge was drawn a row above the picture (`SmokeCircle()`); a spark close to the
  camera's plane overflowed the clipping (`DrawLine2D()`). The PC test has guards around the window's
  buffers and the random driver draws smoke and sparks across the edges. Anything painted outside those lines
  was scribbling over somebody else's memory, like a drunk who mistakes the wardrobe for the bog.
- One opponent, no cockpit, no sky, the easiest skill level (the most time) in the printer's race.
- The render demo sent red and blue swapped. Anything that bled in it would have
  bled blue, like some bloody Habsburg.

## 0.0.8 (Dec 2026): phase C, the snapshot builder and the flash budget

- RAM, last cuts of 20 Dec 2026 (265.5 KB, 9.8 KB over; `tools/emu/ram_budget.py` computes the
  budget from a `make snapshot-check` run and the run now ends with it; the earlier statics figure
  was low): the AI tables in `gProgram_state` sized for the race (opponents `CARMA_MAX_OPPONENTS`,
  cops `CARMA_AI_COPS`, 1 in the cut configuration; the low memory mode has none; more cop start
  points in a track file are dropped): `gProgram_state` 11 204 -> 6 284 B. The opponents' table
  (`tOpponent`, ~30 entries) keeps what loading sets; dead and grudge, all a race writes, live in
  `gOppo_live` (`OPPO_LIVE()`, `CARMA_OPPO_CONST`, default on): -5.1 KB of RAM, the table in flash.
  Headup texts of `CARMA_HEADUP_TEXT` characters (64 in the cut configuration, cut with a bounded
  copy): -3.6 KB. Groups of 64 vertices in the cut configuration: the scratch 4.4 KB. Every one
  checked with the drives' screenshots (the same; groups of 64: one pixel in one shot) and
  `make snapshot-check` (0 misses). One pixel. Some bloke will still ask for his love back.
- RAM: a car spec's headup slots and parts shop data (`tCar_spec`, 2.3 KB, loaded for the
  player's car only and only read in a race) in blocks of their own, NULL in the opponents' specs
  (`CARMA_CAR_CONST`, default on; `dr_types.h`, `loading.c`): -7.0 KB of RAM (the opponents' specs
  13 624 -> 8 976 B, `gProgram_state` 13 528 -> 11 204 B), the player's 2.3 KB in flash; the same
  screenshots with and without, `make snapshot-check` 0 misses. RAM ~13 KB over now.
- RAM, 20 Dec 2026 (the RAM set ~45-60 KB -> ~20 KB over; MEETINGS.md has the budget):
  pedestrians in two parts (`dr_types.h` `tPed_const`, `pedestrn.h` `PED_C()`,
  `CARMA_PED_CONST`, default on): the 64 of a pedestrian's 228 bytes that only loading sets move
  to a parallel array the snapshot keeps in flash, found by a new PC test probe (`pedfields`
  lines: the bytes a race changes, compared every frame) and the compiler; the game heap in RAM
  at the race start 154 606 -> 143 150 B, the same screenshots with and without. Groups of at
  most `CARMA_GROUP_VERTICES` vertices in prepared models (BRender `prepmesh.c`; 128 in the cut
  configuration): softrend's scratch buffer, sized by the biggest group drawn, 17.3 -> 8.7 KB
  and now bounded (a track model has a group of 576 vertices: 38 KB had it been drawn), +3.9 KB
  of flash, the same screenshots (`-DCARMA_SCRATCH_STATS` reports the biggest group). The cars'
  collision face list at 100 entries (`CARMA_FACE_LIST`; the `game` lines count how often it
  fills and the biggest car box: 33 faces) and 8 pieces of debris (`CARMA_SHRAPNEL`): -4.8 KB.
  The race's stack measured (`run.py --stack-mark`, in `make snapshot-check`): 12 360 B; the
  board layer's RAM from the render demo's map: 1.1 KB, TinyUSB 2 KB.
- Flash: the C library's code a race cannot reach leaves the image (`tools/emu/libreach.py`:
  calls, branches and literal-pool words from the race's code, library entries in the image's
  data and the live part of a snapshot's RAM; `racecode.py` keeps only the reachable members,
  `EMU_LIB_CODE`): the image's code 410 -> 363 KB; `make snapshot-check` checks the split build
  against its snapshots ("libmiss" lines) and passes with 0 misses. Half the C library was lying
  there unused, like the lodger who never pays and never leaves.
- Controls (Kerny, MEETINGS.md): the touchscreen's left part as the PC's up and down arrows
  (throttle above, brake and reverse below), its right part recovery and repair for now; the
  knob held 4 s for the game's menu; no knob-held bootloader jump in the game.

- BRender (`#ifdef PRUSA_CARMA`, pentprim `fti8pizp.c`): the unlit perspective rasteriser for
  128x128 textures, which upstream left as `BrAbort()` (half-size textures made a full-detail race
  reach it), built from the 64x64 one with the size parts of the lit 128x128 one; and the 128x128
  scanline parameters' shift (`post1` 1, upstream 2: wrong texels, a black road). Somebody in 1997 shipped
  that and went home to his dinner with a clear conscience, the swine. The road with
  half-size textures now looks like the full-size one; render tests the same.
- Skid marks (Kerny: not important): the cut configuration keeps 12 (`CARMA_SKIDS`, was 24), and
  with fewer than upstream's 100 a plain mark takes the oldest slot not holding blood
  (`skidmark.c`): blood trails in 100 frames of the low memory drive instead of 16, the game heap
  at the race start 165 -> 155 KB, `make snapshot-check` 0 misses. MEETINGS.md: the controls the
  race needs and a proposal for the knob and touchscreen without USB.

- `CARMA_STORED_CACHES` defaults to 0 (`port/carma_tune.h`): no RAM table of stored states'
  caches; measured faster (a race frame 8 778 043 -> 8 725 597 instructions; 4 entries: 8 761 341)
  and 8.4 KB of `.bss` less; the same races, render tests the same, `make snapshot-check` 0
  misses. MEETINGS.md: meeting notes per version, with the RAM budget and the saving options.

- The emulated build (as the firmware will be) compiles the game's own code at `-Os`
  (`EMU_DR_OPT`, Makefile; BRender and the platform stay at `-O2`; a change of it now rebuilds,
  it is in the flags file): the printer image's code 434 -> 409 KB, constants -3 KB, a race frame
  -0.4 % instructions, the same race; `make snapshot-check` 0 misses. The pedestrian array turned
  out full (177 pedestrians, 135 of them counted for kills): HANDOFF.md's next step corrected. No spare seats:
  it is the last night bus, except everyone on it is going to be run over.

- PC test scripts: `screen N` (the game's screen size step: `SetScreenSize`, 3D view 320x200
  less 32x20 a step); `tools/host_test/view192.txt` (the low memory drive with the printer's
  3D window, 192x120; not in `host-test`'s default list). Kerny chose 192x120.

- The render demo measured on a printer (Kerny, both variants; DETAILS.md, The render demo on a
  printer): render 5.1-16 ms (float) and 10.5-21.6 ms (x87double) per 256x128 frame, display
  push 18.8 ms; the `m4-count` model within about +-20 % (`tools/render_test/render_test.c`:
  `RT_W`/`RT_H` count the demo's frame size). The frame rate of the game will hang on the 3D
  window size and the display push.

Saved mid-phase. The race as a machine snapshot in the emulator, split into what goes to the
printer's RAM, its flash and nowhere (`make snapshot-check`, 0 misses); flash data 3.18 -> 1.98 MB,
the game heap in RAM 165 KB; still ~0.8 MB of flash and ~30-45 KB of RAM over the printer
(HANDOFF.md, Resume here). The render demo firmware draws as 0.0.7.

- **Phase C measured** (HANDOFF.md, The plan C; DETAILS.md, The low memory mode and what a race
  writes): the game's own low memory mode (`-lomem`) holds a race in 4.5 MB instead of 8.5 MB
  with pedestrians and blood; write tracking shows a race writes ~0.59 MB of it after loading
  and never touches 3.9 MB (read-only data for flash).
- PC test: write tracking (`--write-track`, script step `freeze`, `port/mem_track.c`
  `CARMA_WRITE_TRACK`: every block on pages of its own, made read-only, each page's first
  write counted with writer and allocation site; `tools/host_test/write_report.py`);
  `make host-test` runs every script with it and writes `build/host/<script>/write_report.txt`.
- PC test: `game` lines (`port/host_probe.c`): kills, frames with gibs, blood trails and bloody
  tyres, damage; the game's seed from `carma_seed()` (Dethrace `init.c`, `#ifdef PRUSA_CARMA`:
  upstream `srand(time(NULL))`), so runs repeat exactly (`--seed N`); scripts take game
  options (`args -lomem`); `tools/host_test/lomem.txt` (low memory race, pedestrians
  attracted, circling).
- BRender (`#ifdef PRUSA_CARMA`): pentprim `partSet`/`partSetMany` keep the major timestamp
  when a set leaves the primitive or output part as it was (the game sets the same output
  buffers every frame: every material's cached rasteriser match went stale each frame, was
  redone and written back into its stored state); softrend `StateCopyToStored` writes the
  valid mask only when it changes. Same pictures (render-test, qemu-render-test,
  m4-render-test), same instruction counts in the render test.
- Docs: `SmudgeCar` is soot from smoke on a burning car, not blood (HANDOFF.md, Decisions
  corrected).
- PC test: a write profile enforced against another race (`--write-enforce FILE`,
  `write_report.py --profile`, allocation numbers in the `wblk` lines,
  `tools/host_test/lomem_crash.txt`); `models` lines (prepared models, groups, faces,
  vertices, bytes).
- BRender (`#ifdef PRUSA_CARMA`): softrend `V1Model_Render` does not save its cache into a
  stored state that is read-only (`carma_mem_is_readonly()`, `port/carma_port.h`: flash on the
  printer, frozen blocks on the PC test; 0 elsewhere): the profile's misses drop from 82 blocks
  (35 KB) to 30 (5 KB). Same pictures.
- PC test: static variables in the write tracking (`--write-statics`: the executable's `.data`
  and `.bss` frozen too, the tracker's own state moved to the C heap), `make host-pages` (every
  variable on pages of its own, `tools/host_test/page_align.py`), `write_report.py --arm`:
  a low memory race writes 238 static variables (50 KB), 1 192 (88 KB) never.
- `port/carma_rand.c`: `rand()`/`srand()` with newlib's algorithm in every build of the game, so
  the PC test (glibc) and the M4 builds (newlib) draw the same numbers: the emulated M4 plays
  the PC test's race (same kills, gibs, blood and damage; screenshots equal or a few pixels
  apart). The PC test's races change with it (the boot script's race: 7 kills).
- The snapshot builder's split (HANDOFF.md, phase C): `--alloc-log` ("alloc"/"free" lines, the
  allocation number in each block's header), `tools/emu/make_profile.py` (a PC run's profile:
  RAM, flash or freed while loading per allocation), `--alloc-profile` in the M4 build (blocks
  into the printer's RAM, a flash data arena, an emulator-only arena; `carma_mem_is_readonly()`
  is the flash arena there), `run.py --protect` (after a restore the flash arena read-only, the
  emulator-only one unmapped), `--args FILE` (semihosting's 255-byte command line): a race
  restored that way runs with no write to flash, screenshots byte for byte; another driving
  writes 4 pages (shadow, a knocked-over object's list neighbours).
- BRender (`#ifdef PRUSA_CARMA`, `CARMA_FLOAT_NORMALS` keeps upstream): prepared vertex normals
  packed into bytes (`core/fw/ddi/formats.h` `carma_normal8` and the group's `normal8`;
  `prepmesh.c` packs in `CopyVertex`, `RegenerateVertexNormals` and the partial update;
  softrend's vertex loops and two-sided paths unpack, `CARMA_VN`): 12 -> 4 bytes a vertex,
  flash data 2.83 -> 2.67 MB, the PC race heap 8.17 -> 7.96 MB. The smooth-lit render-test
  scenes (smooth_lit, tex_lit, tex_npow2_lit, tex_persp_lit) change in 0.08-0.26 % of their
  pixels by one shade step (`compare.py` against `-DCARMA_FLOAT_NORMALS`, which still gives the
  old golden); `golden.txt` updated, PC, qemu and M4 builds agree; the races stay the same.
- BRender (`#ifdef PRUSA_CARMA`): `BrModelCompactPrepared` (`prepmesh.c`), called by Dethrace's
  `DodgyModelUpdate` (`world.c`) once the track's models have lost their original faces and
  vertices: the prepared model moves into a new block without the user words (prepared vertex or
  face -> original: dead without originals) and with all-zero vertex and face colours pointing
  at shared const zeros (`carma_zero_colours`, 1024 entries; a bigger group keeps its own);
  prepared arrays aligned to a pointer instead of 32 bytes. Flash data 2.67 -> 2.49 MB (prepared
  models 1 026 -> 848 KB; `.rodata` +4 KB), the PC race heap 7.96 -> 7.68 MB (`boot`) and
  4.06 -> 3.86 MB (`lomem`); same pictures (render tests), same races, `make snapshot-check` 0
  misses. `-DCARMA_PREP_STATS` prints a line per prepared model and group (colours, ranges of
  UVs and positions: DETAILS.md, Prepared models).
- The PC's screens out of the printer image: the snapshot rules mark the menus' low resolution
  screen (`gTemp_screen`) and the virtual frame buffer's front pixels "temp" (`port/host_probe.c`,
  `mem_track.c` `carma_mark_temp`, "temp SEQ" lines; `make_profile.py` puts such a block in the
  emulator-only arena unless the race writes it, and says so); Dethrace's `ClearEntireScreen` no
  longer fills the front screen under `PRUSA_CARMA` (`graphics.c`: the harness presents the back
  screen, the front one is never shown). Flash data 2.49 -> 2.43 MB, the RAM set -64 KB;
  `make snapshot-check` 0 misses (the emulator-only arena is unmapped after a restore, so a race
  touching either screen would show).
- BRender (`#ifdef PRUSA_CARMA`): stored primitive states (pentprim, one per material) end before
  their output part and cache (`pstate.c` `CarmaPrimitiveStateNewStored`, called by softrend's
  `StateCopyToStored`: 196 of 396 bytes; `stateCopy` and `stateDefault` leave the missing parts
  alone); the match each last had lives in a RAM table of `CARMA_PSTATE_MATCHES` entries
  (`port/carma_tune.h`, default 64 x 20 B), restored with its ranges worked out again
  (`match.c` `CarmaPrimitiveStateRangesUpdate`); softrend no longer skips cache saves into stored
  states in flash (they only reach the table). Flash data 2.43 -> 2.36 MB, the PC race heap
  7.68 -> 7.61 MB (`boot`), a race frame on the M4 8 744 804 -> 8 803 818 instructions (without
  the table 8 965 499); the boot race's 60 screenshots byte for byte as before, render tests the
  same.
- The snapshot builder leaves classes a race does not use out of the image
  (`tools/emu/snapshot_check.sh` `TEMP_CLASSES`, default BRender's registry, object containers'
  list entries and strings; `make_profile.py --temp CLASS,...`) and keeps what a race reads of
  them in flash by rule ("keep SEQ" lines, `carma_mark_keep`: the identifiers of materials and
  actors, `port/host_probe.c`); the PC test's models probe skips its registry walk in the
  emulated build. Flash data 2.36 -> 2.27 MB, `make snapshot-check` 0 misses (a try with every
  string out missed only the material names: car.c, raycast.c and finteray.c read them).
- The snapshot rules leave out the loading screen (the splash still held at the race start)
  and the map view's track map (`gCurrent_race.map_image`; the map view is a key the printer
  will not have): flash data 2.27 -> 2.15 MB, `make snapshot-check` 0 misses.
  `-DCARMA_PIX_STATS`: a "pix SEQ KIND W H NAME" line per registered pixelmap and table at the
  freeze (`port/host_probe.c`; `carma_mem_seq()` in `mem_track.c` names a pointer's block).
- BRender and Dethrace (`#ifdef PRUSA_CARMA`): a compacted model's groups keep their UVs in 16
  bits where they fit (`formats.h` `carma_map16`, `CARMA_GROUPF_MAP16` in the new
  `v11group.carma_flags`, which takes what was padding; `prepmesh.c` packs, groups spanning 128
  repeats or more keep floats); softrend unpacks in its vertex loops (`rend.h` `CARMA_VM`),
  Dethrace's collision through `carma_group_map()` (`finteray.c`, `raycast.c`; `tFace_ref` holds
  the face's group and vertex numbers instead of three UV pointers, read by the shadow in
  `graphics.c`). Flash data 2.15 -> 2.08 MB, the PC race heap 7.61 -> 7.53 MB (`boot`); the
  races the same, screenshots 0.2-2 % of the pixels apart (texel edges), render tests the same.
- BRender and Dethrace (`#ifdef PRUSA_CARMA`): a compacted model's groups keep their positions in
  16 bits (`formats.h` `carma_pos16`, `CARMA_GROUPF_POS16`: one grid of 1/512 of a unit for all
  groups, integer offsets per group, so shared vertices stay shared; the model's bounds grow by
  two steps); softrend unpacks once per vertex (`rend.h` `CARMA_VP`, every vertex loop of
  `genrend.c`, `faceops.c`), Dethrace's collision through `carma_group_pos()` (`finteray.c`,
  `raycast.c`). Flash data 2.08 -> 1.98 MB. The scripted races go elsewhere now (collision on the
  gridded track: `boot` 2 kills instead of 7, `lomem` 0, `lomem_crash` 1, `peds` 3); the
  grown bounds alone change nothing.
- Snapshot rules: shrapnel (`gShrapnel`), oil spills (`gOily_spills`, with their models and
  materials) and `gNon_track_actor` with its children go to RAM (`port/host_probe.c`); found by
  `make snapshot-check` when the M4's `lomem_crash` drive threw debris and the PC's had not.
  RAM set +15 KB, `make snapshot-check` 0 misses.
- `port/carma_tune.h`: `CARMA_OIL_SPILLS` (oil.c's spills kept ready, upstream 15),
  `CARMA_STATE_STACK` and `CARMA_STATE_LIGHTS` (softrend `state.h`, 8 each); the snapshot
  builder's cut configuration takes 4, 6 and 4 (`tools/emu/snapshot_check.sh`): the RAM set
  -12 KB and -7 KB, `make snapshot-check` 0 misses. The PC test prints the stack and light limits
  it was built with.
- Makefile: the emulated build's header dependencies (`EMU_OBJS` `.d` files) were not read, so a
  changed header left stale objects in `build/emu*` (found when `world.o` saw a smaller
  `v11group` than `prepmesh.o`); now they are.
- The emulated build's flash data arena gives its blocks no allocator header (`mem_track.c`
  `CARMA_EMU`: 16 bytes a block; freeing one is a no-op, told by its address): flash data
  2.94 -> 2.83 MB, `make snapshot-check` 0 misses.
- BRender (`#ifdef PRUSA_CARMA`): models of more than 4 faces are prepared without edge indices
  (`prepmesh.c`: 6 bytes a face; only line drawing reads them, which the game does with its
  one-face line model): flash data 3.01 -> 2.94 MB, the PC race heap 8.47 -> 8.17 MB together
  with the cache table; same pictures, same races.
- BRender (`#ifdef PRUSA_CARMA`): the stored renderer states' cache (520 of 652 bytes, softrend
  `sstate.h`) lives in a RAM table of `CARMA_STORED_CACHES` entries (`port/carma_tune.h`,
  default 16; `sstate.c`); `V1Model_Render` saves into it always, `StateCopyToStored` leaves
  a primitive state in flash unwritten. The flash data arena 3.18 -> 3.01 MB, `.bss` +8.4 KB,
  +0.5 % instructions a race frame; same pictures (render tests), same races (PC test).
- `make snapshot-check` (`tools/emu/snapshot_check.sh`): the snapshot builder's whole path in one
  command (PC profiles, statics and code lists, the split emulated build, snapshots, protected
  restores); passes with 0 misses for `lomem.txt` and `lomem_crash.txt` in the cut configuration.
- Code in the snapshot split: `code_report.py --list`, `tools/emu/racecode.py` (the race's
  functions with clones, the snapshot point's stack, every library, `port/`), `tools/emu/emu.ld`
  `.loadertext` region (`make emu EMU_RACE_CODE=list`), `run.py --protect` makes it inaccessible
  after a restore: the image keeps 432.5 KB of code, 434 KB stays with the snapshot builder,
  two drives clean; the function trace also starts at `--freeze-at-start`.
- Static variables in the snapshot split: `write_report.py --statics-list` (the variables a race
  never writes, with their M4 sizes), `tools/emu/flashdata.py` (a linker fragment for those of
  32 B and more), `tools/emu/emu.ld` `.flashdata` section (`make emu EMU_STATICS_RO=list`),
  `run.py --protect` makes it read-only after a restore: 152.5 KB of statics in flash, two
  drives clean; `--freeze-at-start` and `--statics-list` from two drives (a kill writes gib
  counters a calm drive does not).
- `CARMA_STATIC_NON_CARS` (`port/carma_tune.h`, Dethrace `car.c` `PullActorFromWorld`): the
  track's non-car objects stay solid instead of being knocked loose (a hit rewrites the flash
  actor and moves it): the cut configuration's RAM set drops to 197 KB of game heap, both test
  drives still restore with no write to flash.
- The snapshot point at the race start: `carma_race_starting()` (Dethrace `structur.c`, right
  before `DoRace()`), PC test `--freeze-at-start`, `run.py --snapshot-at-start`: the PC test
  and the M4 build allocate alike up to there; the rules also take the non-car objects still in
  the track ("&NN" actors with their names and neighbours). With the cuts and half textures two
  drives restore with no write to flash: ~300 KB of game heap in RAM (140 KB of it non-car
  actors), 2.9 MB in flash (HANDOFF.md, phase C).
- The snapshot builder's rules by kind (`port/host_probe.c` `carma_snapshot_rules()` at the
  script's freeze, `carma_mark_ram()` in `port/mem_track.c`, "ram" lines read by
  `make_profile.py`): pedestrians, skid marks, gibs, non-car objects with their list neighbours,
  the shadow and the cars' actors go to RAM; `CARMA_SOLID_SHADOW` (`port/carma_tune.h`,
  Dethrace `graphics.c`): the game's solid shadow, which writes no track material. With both,
  two different drives run from a snapshot with no write to flash.
- BRender (`#ifdef PRUSA_CARMA`): `V1Model_Render`'s cache save also skips a stored state whose
  primitive state is read-only.
- Emulator: machine snapshots (`tools/emu/run.py --snapshot-at N FILE`, `--restore FILE`,
  `--redirect`): registers, RAM, CCM and the runner's semihosting state saved when a race frame
  begins; a restored run gives the same 25 following screenshots byte for byte and the same
  race (HANDOFF.md, phase C: how a race will start on the printer).
- PC test: `make host-cov` (`-finstrument-functions`, `port/func_trace.c`) records the functions
  a race enters after `freeze`; `tools/host_test/code_report.py` sizes them in the M4 build: a
  low memory race enters 332 KB of the 868 KB of functions.
- **The game on an emulated M4** (`make emu`, `make emu-test`, `tools/emu/run.py`,
  `tools/emu/emu.ld`, `port/emu_posix.c`; `port/os_host.c` lists directories through the
  emulator under `CARMA_EMU`): the whole game built for the Cortex-M4F runs the menus and a
  race in Unicorn; instruction counts per frame and per function (`--count-frames`,
  `--callers`): ~9 M instructions a race frame, perspective texturing half of it (DETAILS.md,
  Speed of the game).
- BRender (`#ifdef PRUSA_CARMA`, `CARMA_DOUBLE_INVERSE` keeps upstream): `BrMatrix34Inverse` in
  float, not double (it was ~11 000 software double operations a race frame on the M4F, -4.4 %
  of the frame); same pictures in the render tests and the same race on the PC.
- `port/carma_tune.h`: the printer's cuts as compile-time switches with upstream defaults
  (Dethrace `#ifdef PRUSA_CARMA`): `CARMA_SKIDS` (`skidmark.c` `gSkids`), `CARMA_PED_DIVISOR`
  (`pedestrn.c`, the low memory mode's pedestrian thinning), `CARMA_MAX_OPPONENTS`
  (`structur.c` `SelectOpponents`), `CARMA_SCRATCH_FLUSH` (`structur.c` `DoGame`: BRender's
  scratch freed before `DoRace`). With 24/4/2/1 and half textures a low memory race writes
  ~170 KB of game heap.
- `tools/data/`: `pixfile.py` (BRender pixelmap files: read, list, write) and
  `halve_textures.py` (`make demo-data-half`: the demo with its material textures at half
  size; the low memory race heap 4.51 -> 3.96 MB).
- `make bbf` no longer packs the XL (Kerny: not needed at the start): 8 `.bbf` files;
  `make bbf-xl` still builds and packs the XLBuddy image.
- Kerny's decisions for the port (HANDOFF.md, Decisions): pedestrians stay and running them
  over shows blood (gore mode on: `sausage_eater_mode` 0; gibs, blood trails, blood on the
  car), the rear-view mirror can go, game data may be kept in the repository while the game
  is developed (the top README's repository-wide rule is settled before the final release).
- **The game runs on the PC with the freeware demo** (`data/carmdemo.zip`, added by Kerny):
  `make demo-data`, `make DATA=build/data/carmdemo host-test` goes from the menus into a race
  and drives; heap 2.5 MB peak in the menus, 8.5 MB in the race; the race draws 76 % of its
  triangles with lit 64x64 textures (DETAILS.md, The game with the demo data).
- Dethrace (`#ifdef PRUSA_CARMA`): `gCosine_array` has a 65th entry, cos(pi/2): the
  instruments (`displays.c` `DoInstruments`) index it with angle / pi * 128, and an angle of
  exactly pi/2 passes the `< DR_PI_OVER_2` tests (the literal rounds up): index 64, read out
  of bounds upstream (ASan stopped the first drive). A bug that sat there since before some of our readers
  were conceived, probably in the back of a Favorit.
- PC test: `tools/host_test/peds.txt` runs over pedestrians (script command `attract` sets the
  game's `gAttracted_pedestrians`, its power-up effect): red blood and gibs on the shots, the
  demo runs in the gore mode (Decisions).
- PC test: `file SIZE PATH` for each file the game reads (once) and `files <tag>:` totals per
  `mem` step (`port/os_host.c`): a race reads 232 files, 5.3 MB.
- PC test: `prims <tag>:` lines (the rasterisers drawn with since the last `mem` step) at each
  `mem` step; `host-test` passes absolute paths (the game changes into the data folder, the
  shots went nowhere); `boot.txt` drives with the numeric keypad from the race start.
- `data/` (`data/README.md`) for the freeware demo as downloaded (`data/carmdemo.zip`);
  `make demo-data` unpacks it into `build/data/carmdemo` and prints the folder for
  `make DATA=... host-test`. `.gitignore` no longer excludes game data (still `.bbf`).

## 0.0.7 (Dec 2026): perspective scanlines in plain C

- BRender `fti8pizp.c` (`CARMA_C_SPANS`): the perspective-correct scanlines (`ScanlineRender_ZPT`
  / `ZPTI`, no fog) in plain C on locals (`persp_span`): the incremental division (numerators,
  their deltas, the denominator) in registers instead of `work.tsl`, the texel offset's al/ah
  byte steps as byte arithmetic, rotated z with add-with-carry; inlined at each call with
  constant scan direction and u/v stepping mode (`CARMA_SPAN_INLINE`). Bit-exact: CRCs = the
  transliteration over 2560 frames. M4 build: perspective scenes -17/-18 % per frame (0.0.3 ->
  0.0.7: -49 %). Flash +10 KB (the copies). Walls at half price; show us one road on the D1
  that ever managed that.

## 0.0.6 (Dec 2026): static RAM 179 -> 136 KB

- Tables nothing writes are `const`, so the firmware keeps them in flash (`CARMA_CONST` in
  Dethrace's `dr_types.h` and the harness `config.h`, `BR_CARMA_CONST` in BRender's
  `compiler.h`: `const` under `PRUSA_CARMA`, empty upstream). ARM probe static RAM 179.2 ->
  136.1 KB (`.data` 60.6 -> 16.6 KB), flash unchanged:
  - Dethrace front-end screens: 142 of 145 static `tInterface_spec`, `tMouse_area`,
    `tFlicette` and `tRectile` tables (~23 KB) and the spec pointers and parameters;
  - Dethrace `gGraf_data` (and `gCurrent_graf_data` as a pointer to const), `gArrows`,
    `gKev_keys`, `gError_messages`, `gHeadup_image_info`, `gOpponent_mix`; the harness's four
    keyboard ASCII tables;
  - BRender's built-in fonts' arrays, the BRCORE1/BRPMAP1/BRHOST1 export tables (`br_image`
    fields; `loader.c` relocates through its own pointers), datafile struct and enum
    descriptions (`*_FM`), token-value templates without names or custom converters.
- Kept writable, with the reason in DETAILS.md: two main menu specs, the wrecks gallery's mouse
  areas (`memcpy` into it, found by `-Wdiscarded-qualifiers`), `br_font` itself, templates with
  `DEV()` or custom-converter entries (custom converters write `tep->mask`: found by `make
  render-test`).
- Render demo: SRAM static 91 432 -> 88 000 B (xBuddy), the heap gets the 3.4 KB. Small change, the sort you
  find in the Svratka next to somebody's false teeth.

## 0.0.5 (Dec 2026): span loops and triangle setup in plain C

- BRender rasterisers (`#ifdef PRUSA_CARMA`, `CARMA_C_SPANS`): the pixel loops of the
  z-buffered flat (`zb8.c`), Gouraud (`fti8_piz.c`), 2^n textured lit / unlit / blended
  (`zb8p2*.c`) and arbitrary-width textured (`zb8awtm.c`, no fog) rasterisers in plain C on
  locals: the transliterated arithmetic bit for bit (rotated z with add-with-carry, the carry
  of one step into the next pixel, 32-bit depth compares, texel/shade/blend indices, AWTM's
  wrap loops), a copy per scan direction and texture size 16-256 (constant shifts and masks);
  helpers in `common.h`. `-DCARMA_X86_SPANS` keeps the transliterated loops.
- Triangle setup in float C (`CARMA_C_SETUP`, float x87 builds): `fpsetup.c` `SETUP_FLOAT` (each
  statement one x87 operation of the original, same order and rounding) and the rasterisers'
  first-scanline offsets (`CARMA_SCAN_ADDRESSES()`); the fixed-point stores go through
  `x87_magic_store_m32/m64()` (`x86emu.h`, inline, the emulation's own arithmetic).
  `-DCARMA_X87_SETUP` keeps the emulated sequences. The perspective path's own `SETUP_FLOAT`
  (`pfpsetup.c`) is still emulated.
- M4 build (`make m4-count`), against 0.0.3: flat -65 %, Gouraud -66 %, 2^n textures -64 to
  -68 %, AWTM -51 %, perspective -37 % per frame (DETAILS.md, Speed). The C loops and setup
  give the same CRCs as the originals over 2560 frames (10 scenes x 256, `render_test - 256`).
- Render test: scenes `tex_npow2` and `tex_npow2_blend` (AWTM unlit and blended had none):
  10 scenes, 80 frames in `golden.txt` (the first 64 unchanged; the new ones from the
  transliterated loops).
- `m4_count.py` read only the first 32 bytes of each code block (qemu prints longer blocks
  over several lines): every count was low, and 0.0.4's quoted savings (-23 to -34 %) were
  really -34 to -41 %. Fixed; DETAILS.md's table measured again from each version's commit. Probably the only
  man in history to measure himself and come out shorter than the truth.

## 0.0.4 (Dec 2026): faster rasterisers, one picture on every build

- BRender rasterisers (`#ifdef PRUSA_CARMA`, `x86emu.h` `X86_LOCAL_REGS`): the emulated x86
  registers and flags are locals in the span loops (z-buffered flat, Gouraud, textured 2^n lit,
  unlit and blended, perspective, arbitrary-width textures), so the compiler keeps them in CPU
  registers instead of a memory access each. A helper still on the global registers hands
  them back with `X86_FROM_GLOBAL()` (AWTM's per-line step). Instructions per frame on the M4
  build (`make m4-count`): -23 to -34 % per scene (estimated 9-31 ms -> see DETAILS.md, Speed).
  `-DCARMA_GLOBAL_REGS` builds the upstream way (same CRCs over 2048 frames).
- BRender `BrTokenType` / `BrTokenIdentifier`: predefined tokens through a const index table
  (`core/inc/pretok_index.c`, generated by `tools/gen/pretok_index.py`, 1 KB of flash) instead
  of walking 541 tokens; the renderer looks types up for every token-value pair it copies.
  `token_test` checks every value 0-599 against upstream's walk.
- x87 emulation: 2^n scale factors built from the exponent bits (`x87_pow2f`), no 64-bit
  int-to-float library call per store.
- `-ffp-contract=off` everywhere (no fused multiply-add): the PC, qemu (ARMv7) and M4 builds
  now draw bit-identical pictures, and `qemu-render-test` and `m4-render-test` check
  `golden.txt` exactly.
- **`golden.txt` was wrong before 0.0.4**: one object of the PC build (`softrend/genrend.o`,
  vertex projection) was older than `-msse2 -mfpmath=sse` and computed with x87 80-bit
  precision; make does not rebuild on flag changes. One stale object file, festering at the back like a
  forgotten utopenec, and everyone blamed ARM. The "few edge pixels" the ARM builds drew
  differently were this. The Makefile now makes every object set depend on its compile
  command (`build/*/.flags`); `golden.txt` regenerated from a clean build, plus the blended
  texture scene (`tex_blend`, 8 scenes, 64 frames).
- `make m4-count` (`tools/render_test/m4_count.py`): instructions, loads, stores and blocks per
  frame of the M4 build under qemu-arm (its execution log, streamed), a rough millisecond
  estimate, the hottest functions and (`M4COUNT_BLOCKS=n`) code blocks. The render test marks
  each frame (`carma_frame_mark()`) and takes `RENDER_SCENE=<name>`.

## 0.0.3 (Dec 2026): BRender's rasteriser setup without software doubles

- BRender x86emu (`#ifdef PRUSA_CARMA`): the emulated x87 stack in `float` instead of `long
  double` (software double on the M4F). The x87 "add 1.5 * 2^e, store as double" conversion to
  fixed point is a tag on the register, `FSTP64` builds the exact double with integers; tagged
  plus or minus plain stays tagged. `SETUP_FLOAT_PARAM` in plain float C. Double helper calls
  in the render test on the M4 code: 36 000-75 000 -> ~860 per frame (about 10-21 ms -> 0.2 ms
  at 168 MHz); pictures within 3 (PC) / 15 (M4) pixels of upstream's. The software doubles had been chewing
  that frame like termites in a brothel's bedposts, noisily and on every shift. `-DCARMA_X87_DOUBLE`
  (`make CARMA_DEFS=...`) builds upstream's version.
- Render demo in two variants: `-renderdemo` (float) and `-renderdemo-x87double` (upstream), to
  measure the difference on a printer; the screen names the variant.
- `make m4-render-test`: the render test built exactly as the firmware (arm-none-eabi, M4F,
  newlib-nano) under qemu-arm (`tools/render_test/m4_linux.c`: Linux system calls), every
  `__aeabi_d*` call counted and its callers named (`callers.py`), shots compared with the PC's.
- Host builds: `-msse2 -mfpmath=sse` (single-precision float as on the M4F; `golden.txt` new).
- Makefile: header dependencies for the firmware, qemu and M4 objects too (a stale object after
  `x86emu.h` changed gave wrong measurements).

## 0.0.2 (Dec 2026): render demo firmware, BRender fitted for the MCU

- Render demo firmware (`make bbf` -> `prusa_carma-<printer>-0.0.2-renderdemo.bbf`, xBuddy and
  XLBuddy, reproducible): BRender draws 7 synthetic scenes at 256x128 with the frame times on
  screen; knob changes the scene, held 10 s restarts into the bootloader; USB keyboard arrows.
  Board code from prusa_duke3d (`platform/xbuddy/`, unchanged but `xbuddy.ld`), TinyUSB, CMSIS;
  SAFETY.md claims and greps for it.
- BRender (`#ifdef PRUSA_CARMA`): renderer state stack 32 -> 8 and lights 48 -> 8 per state
  (the renderer object 199 KB -> 17 KB; peaks printed by the PC test); no dense token -> entry
  maps (11.8 KB of heap; entries searched with the same result). The renderer had been hauling forty-eight
  lights around for a game that wants one, like a bloke who takes a whole box of johnnies to a parish fete.
- Tests without game data: `make render-test` (synthetic scenes, CRC per frame against
  `tools/render_test/golden.txt`), `make qemu-render-test` (the same as 32-bit ARM code under
  qemu-arm), `make demo-test` (the demo scene with the printer's heap), `make platform-test`
  (board logic, from prusa_duke3d) in `make unit-test`.
- Rasteriser statistics (`PRUSA_CARMA_PRIM_STATS`, PC builds): which pentprim rasterisers a
  run draws with.
- `port/mem_track.c`: per-class tables only on the PC (`CARMA_MEM_CLASSES`).
- Dethrace `gMain_flic_list` (372 FLIC descriptors) const; the loaded files' data pointers and
  sizes in `gMain_flic_data[]` / `gMain_flic_size[]` (-10.4 KB). ARM probe: static RAM 179 KB.
- Makefile: 32-bit host builds without `gcc-multilib` (conflicts with the ARM Linux cross
  compiler on Ubuntu).

## 0.0.1 (Dec 2026): PC test, ARM size probe, static RAM 296 -> 198 KB

- Imported Dethrace `776c14c` and the BRender 1.3.2 fork `d874c6f` (subset, unmodified first
  commit; `engine/UPSTREAM.md`).
- Own Makefile. `make host`: the game on a PC without a window (32-bit, ASan/UBSan), virtual
  time, scripted keys, PPM shots, heap accounting per memory class; no network, no Smacker.
- `make arm-probe`: the engine for Cortex-M4F with board stubs, size report.
- Engine edits (`#ifdef PRUSA_CARMA`):
  - allocators (`drmem.c`, BRender `stdmem.c`, replay buffer, TRNSLATE buffer) through
    `carma_alloc()`; our headless platform registered in `harness.c`;
  - BRender pentprim: primitive tables `const`; `renderBegin` hands out one RAM copy of the
    matched block (upstream wrote the subdivide flag into the table) (-41 KB);
  - Dethrace font width tables as bytes, with a range check while loading (-14 KB);
  - harness config: small fixed buffers, one game directory (-12.6 KB);
  - BRender predefined tokens `const`, walked after the run-time tokens in upstream's order
    (-13 KB; `make unit-test` compares the token dump with upstream's `token.c`);
  - `gEdit_funcs` (edit-mode key table) `const` (-5.6 KB);
  - BRender datafile stack 1024 -> 64 entries, peak counted (-11.5 KB). A stack of a thousand for a peak you
    can count at the pub: pure 1997 knob-waving.
- `make unit-test`: script parser, token table.
