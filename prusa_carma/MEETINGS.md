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

**State** (cut configuration, `make snapshot-check`, 0 misses): the printer image would be
~2.77 MB against 1 965 KB of flash (data 1.98 MB, code 409 KB, constants 229 KB, flash
statics 153 KB).

**RAM budget** (255.75 KB: 192 KB SRAM + 64 KB CCM):

| Part | KB |
|---|---|
| game heap at the race start (blocks the race writes; 12 skid marks) | 155 |
| allocated during the race (the renderer's scratch 17.3 KB, gibs, skid models) | ~18 |
| written static variables of the game (the PC test's own tables left out; -8.4 KB since the cache table went) | ~42 |
| 3D buffers at 192x120 (8-bit colour 23 KB, 16-bit depth 46 KB) | 69 |
| stack | ~16 (to measure on the printer) |
| board layer (display, USB, controls) | to measure |
| **sum** | **~300 + board: ~45-60 KB over** |

**Done for RAM in 0.0.8**: 12 skid marks with blood kept longest (-10.5 KB), no stored states' cache table (`CARMA_STORED_CACHES` 0: -8.4 KB, and
a race frame 0.6 % faster: ~50 materials a frame cycled through its 16 entries, the search cost
more than the hits saved), 4 oil spills instead of 15 (-12 KB), a 6-deep state stack with 4
light slots (-7 KB), the PC's front screen no longer written (-64 KB of the PC set), shorter
stored primitive states (-1.8 KB), prepared arrays aligned to a pointer (~-11 KB of RAM models).
Checked and dropped: shrinking the pedestrian array (it is full: 177 pedestrians load, 135 of
them count for kills).

**Options** (open: engineering, to do; Kerny: content, his decision):

| Option | Saves | Cost, risk | Status |
|---|---|---|---|
| Renderer scratch: groups split at <= 128 vertices in every model (`PrepareGroups`; 64 B a vertex, sized by the biggest group drawn, ~250 vertices) | ~8 KB | vertices on the split duplicated (flash), more work per group | open |
| Compact pedestrian state (~85 of the 228 B a pedestrian are set while loading: a table in flash) | ~15 KB | `pedestrn.c` reads the fields everywhere | open |
| Collision face list 150 -> 100 entries (`gFace_list__car`, 72 B each) | 3.6 KB | needs the peak in use measured first | open |
| Oil spills 4 -> 2, shrapnel 15 -> 8 | ~3 KB | fewer effects at once | open |
| Depth buffer in two half-height passes | 23 KB | the geometry twice (~+30 % a frame) | last resort |
| Pedestrians 1 in 5 (`CARMA_PED_DIVISOR` 5; now 1 in 4) | ~12 KB | fewer pedestrians | Kerny |
| Pedestrians 1 in 6 | ~20 KB | | Kerny |
| Opponents 2 -> 1 (`CARMA_MAX_OPPONENTS`) | ~10 KB | less of a race | Kerny |
| USB host left out of the game firmware (TinyUSB in the render demo: ~2 KB of RAM, ~17 KB of code) | ~2 KB (and ~17 KB of flash) | no keyboard | Kerny's idea, phase D |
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

**Open for Kerny**: the content cuts above; the external flash or data cuts for the last
~0.8 MB of flash (HANDOFF.md, the budget table).
