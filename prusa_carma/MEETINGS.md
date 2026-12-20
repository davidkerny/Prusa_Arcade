# Meeting notes: prusa_carma

Running notes per development version: what Kerny decided, what came back from the printer,
what is open, and **the options for saving RAM** with their sizes (the printer's RAM is the
tightest budget). Each new version gets its own section on top. The plan stays in HANDOFF.md,
the measurements in DETAILS.md, the changes in CHANGELOG.md.

## 0.0.8 (Dec 2026, work in progress)

**Decided (Kerny)**
- The 3D view is 192x120 (160x100 too small; ~20 fps is playable). The final layout on the
  display (1:1, 1.5x or 2x) and the frame rate get decided once the game runs on the printer;
  phase D makes the scale a switch.
- Skid marks are not important and may be cut (20 Dec 2026): the cut configuration keeps 12
  (`CARMA_SKIDS`, was 24), and with few of them a plain mark no longer takes a slot holding
  blood (`skidmark.c`), so the blood trail stays in sight longer (the low memory drive: blood
  trails in 100 frames instead of 16).
- USB is probably not needed (20 Dec 2026): driving as in prusa_doom, forward and back on the
  touchscreen, steering on the knob (controls below).
- No knob-held-10-s jump to the bootloader in the game (20 Dec 2026): the reset button by the
  display restarts the printer at once, and the bootloader that runs on every start flashes a
  `.bbf` from the USB stick (the way back to the official firmware), so no such failsafe is
  needed; holding the knob is free for the handbrake. (The render demo keeps its 10 s hold.)
  Instead, the knob held 4 s opens the game's menu (pause), Kerny 20 Dec 2026: the handbrake
  works while the knob is held, at 4 s it lets go and the menu opens (a handbrake is rarely held
  that long), so no pause button on the touchscreen is needed.
- The touchscreen (Kerny, 20 Dec 2026): its **left part** drives, the upper half the throttle,
  the lower half the brake and reverse at a standstill, which is exactly what the PC's up and
  down arrows do (the car's key slots 48 and 49, accelerate and brake, `controls.c`; the key map
  puts the arrows or the keypad's 8 and 2 on them); its
  **right part** holds recovery and repair for now. Both get refined once the game is playable
  and the ergonomics are tried on the printer.
- Standing decisions from before (HANDOFF.md, Decisions): pedestrians stay and running them over
  shows blood (fewer at a time is fine, none is not); no XL builds for now; the rear-view mirror
  may go; game data may live in the repository while the game is developed.

**From the printer** (Kerny, the 0.0.8 render demo; DETAILS.md, The render demo on a printer):
float render 5.1-16 ms per 256x128 frame, x87double 10.5-21.6 ms, the display push 18.8 ms in
every scene and not overlapped; the emulator's estimates hold to about +-20 %.

**State** (cut configuration, `make snapshot-check`, 0 misses; 20 Dec 2026): the printer image
would be ~2.74 MB against 1 965 KB of flash (data 1.99 MB, code 362 KB, constants 229 KB, flash
statics 153 KB): ~760 KB over; RAM ~269 KB against 255.75 KB: ~13 KB over (was ~45-60).

**RAM budget** (255.75 KB: 192 KB SRAM + 64 KB CCM):

| Part | KB |
|---|---|
| game heap at the race start (blocks the race writes; was 155 before the pedestrians' and car specs' splits) | 138 |
| allocated during the race (the renderer's scratch 8.7 KB at most since groups hold 128 vertices at most, was 17.3; gibs, skid models) | ~9.5 |
| written static variables of the game (the PC test's own tables left out; the face list at 100 entries; the player's car spec 2.3 KB smaller) | ~36 |
| 3D buffers at 192x120 (8-bit colour 23 KB, 16-bit depth 46 KB) | 69 |
| stack (measured in the emulator, `run.py --stack-mark`: 12.1 KB at most in both drives; + the board's interrupts) | ~14 |
| board layer (the render demo's map: display, touch, knob, LEDs, sound 1.1 KB; TinyUSB 2 KB) | ~3 |
| **sum** | **~269: ~13 KB over** |

**Done for RAM in 0.0.8**: the car specs' headup slots and parts shop data (2.3 KB of every
`tCar_spec`, loaded for the player's car only, read only by the headups and the menus) as blocks
of their own, NULL in the opponents' specs (`CARMA_CAR_CONST`: -7.0 KB, the same game; 20 Dec
2026), pedestrians in two parts (20 Dec 2026: the 64 of a pedestrian's 228
bytes that only loading sets, its sequences, actions, path, sounds, credit value and kind, in a
parallel array the snapshot keeps in flash, `CARMA_PED_CONST`: -11.2 KB, the same game), groups of
at most 128 vertices in prepared models (`CARMA_GROUP_VERTICES`: the renderer's scratch 17.3 ->
8.7 KB at most, and bounded: a track model's group of 576 vertices, not drawn in the drives,
would have taken 38 KB; +3.9 KB of flash, the same pictures), the cars' collision face list 150
-> 100 entries (`CARMA_FACE_LIST`: -3.6 KB; the biggest car box in four drives holds 33 faces, the
list fills 1-2 times in 100 frames instead of about once, the same races), 8 pieces of debris
instead of 15 (`CARMA_SHRAPNEL`: -1.2 KB), 12 skid marks with blood kept longest (-10.5 KB), no stored states' cache table (`CARMA_STORED_CACHES` 0: -8.4 KB, and
a race frame 0.6 % faster: ~50 materials a frame cycled through its 16 entries, the search cost
more than the hits saved), 4 oil spills instead of 15 (-12 KB), a 6-deep state stack with 4
light slots (-7 KB), the PC's front screen no longer written (-64 KB of the PC set), shorter
stored primitive states (-1.8 KB), prepared arrays aligned to a pointer (~-11 KB of RAM models).
Checked and dropped: shrinking the pedestrian array (it is full: 177 pedestrians load, 135 of
them count for kills).

**Options** (open: engineering, to do; Kerny: content, his decision):

| Option | Saves | Cost, risk | Status |
|---|---|---|---|
| Renderer scratch: groups split at <= 128 vertices in every model (`PrepareGroups`; 64 B a vertex, sized by the biggest group drawn: the player's car, 255 vertices) | 8.6 KB | +3.9 KB of flash (shared vertices twice) | **done** |
| Groups of at most 64 vertices instead of 128 (`CARMA_GROUP_VERTICES=64`, tried) | 4.3 KB more (scratch 4.4 KB) | +12 KB of flash, more groups to set up; 1 pixel of 64 000 in one shot of each drive (a depth tie) | ready, open |
| Car specs' headup slots and parts shop data out of the specs (`CARMA_CAR_CONST`) | 7.0 KB | +2.3 KB of flash | **done** |
| Headup texts 250 -> 64 characters (`gHeadups`, 15 slots) | ~2.8 KB | a long message cut short (the 192-pixel view shows ~30 characters anyway) | open |
| Compact pedestrian state (the fields only loading sets in a flash array; found by a probe and the compiler: 64 of the 228 B) | 11.2 KB | +11.2 KB of flash, +1.5 KB of code | **done** |
| The rest of the car spec (4.5 KB a car now: damage units, trails, positions and the physics are written; what is left read-only is small arrays spread over many files) | ~1-2 KB | many files | low |
| Collision face list 150 -> 100 entries (`gFace_list__car`, 72 B each) | 3.6 KB | the biggest car box seen holds 33 faces | **done** |
| Shrapnel 15 -> 8 | 1.2 KB | fewer pieces of debris at once | **done** |
| Oil spills 4 -> 2 | ~2.2 KB | 4 covers a wreck of every car in the race | kept at 4 |
| Renderer state stack 6 -> 5 levels (a race reaches 5) | 1.4 KB | no spare level | open |
| Depth buffer in two half-height passes | 23 KB | the geometry twice (~+30 % a frame) | last resort |
| Pedestrians 1 in 5 (`CARMA_PED_DIVISOR` 5; now 1 in 4) | ~12 KB | fewer pedestrians | Kerny |
| Pedestrians 1 in 6 | ~20 KB | | Kerny |
| Opponents 2 -> 1 (`CARMA_MAX_OPPONENTS`) | ~10 KB | less of a race | Kerny |
| USB host left out of the game firmware (TinyUSB in the render demo: 2.0 KB of RAM measured, ~17 KB of code) | 2 KB (and ~17 KB of flash) | no keyboard | Kerny's idea, phase D |
| The display push overlapped with the next frame (DMA from a second 8-bit frame) | costs 23 KB | +~8 fps | once the RAM fits |

**Controls** (what the race reads, `controls.c`; a proposal for the printer's knob and
touchscreen, without USB):

| Action | Game key | Printer | |
|---|---|---|---|
| accelerate | up | touch, left part, upper half (hold): the PC's up arrow | needed (Kerny) |
| brake, then reverse at a standstill | down | touch, left part, lower half (hold): the PC's down arrow | needed (Kerny) |
| steer left / right | left / right | knob turn (each detent steers for a moment, faster turning longer) | needed |
| handbrake (tight turns, slides) | space | knob held (under 4 s) | needed (no bootloader jump on the knob in the game: Kerny, above) |
| recovery (car back on the track, costs credits) | Ins | touch, right part (for now) | needed: a stuck or upside-down car otherwise ends the race |
| repair (held, costs credits) | Backspace | touch, right part, held (for now) | needed |
| pause, quit the race (the game's menu) | Esc | knob held 4 s | needed (Kerny) |
| camera, look left / right / behind | C, F-keys, Q/W/E | pause menu or none | optional |
| horn, buying armour, power or offence in the race | H, F5-F7 | pause menu or none | optional |
| map, mirror, pratcam, screen size, sound, pedestrians on/off, cheats, network | Tab, M, P, ... | none | not needed (map and mirror are out) |

The touchscreen's left part is the pedals, its right part the recovery and repair buttons (for
now, Kerny); the touch controller reads several fingers, so a button works while the throttle is
held.

**Found and fixed in 0.0.8**: perspective textures of 128x128 (half-size data turns 256x256 walls
and roads into 128x128 ones): upstream had no unlit 128x128 perspective rasteriser (`BrAbort()`:
a full-detail race crashed) and its 128x128 scanline parameters had the wrong shift (the
texture read wrong texels, the road black). Both fixed in `fti8pizp.c`.

**Flash in 0.0.8** (20 Dec 2026): the C library's code a race cannot reach left the image
(`tools/emu/libreach.py`: from the race's code, its data and the snapshot's RAM; the scanf family,
`strtod`, `qsort`, time, `pow`/`exp`/`log`, unwinding: the image's code 410 -> 363 KB, `make
snapshot-check` checks that nothing reachable is out). A small `printf` saves less now: the
race's own `sprintf` (headups) and debug prints keep the printf family.

**Open for Kerny**: the content cuts above; the external flash or data cuts for the last
~760 KB of flash (HANDOFF.md, the budget table).
