# HANDOFF: prusa_duke3d

In main since 0.2.0 (merged from branch `prusa_duke3d`, Dec 2026). Version 0.2.1
(`VERSION`): **playable build, E1L1, runs on a printer** at fairly playable frame rates, best
with a USB mouse and keyboard through a hub; touch and knob work too (first report of 0.2.0).
0.2.1 = 0.2.0 with red and blue the right way round, **not tried on a printer yet**.
Earlier: 0.1.0 ran (the knob did not turn the player, fixed in 0.1.1), 0.1.2 ran (no mouse
code yet). Read AGENTS.md (rules), DETAILS.md (numbers) and SAFETY.md (claims and their
checks) too.

## Approach

- Engine: next-hack's MGM240_DukeNukem3D (`3bc80aa`, GPL v3, Chocolate Duke3D based, runs in
  256 KB RAM), vendored in `engine/buildengine/` (Build engine) and `engine/game/`; our edits
  are under `#ifdef XBUDDY`. `engine/mgm240_port/` = his board layer, reference only.
  (Not `engine/build/`: the repo-level .gitignore ignores `build/`.)
- `port/nh/*.h` + `port/duke_port.c` replace his `Port/` API (external flash, internal-flash
  cache, display buffer, gamepad, sound, CRC) on any platform; `port/duke_port.h` = the
  platform hooks. `port/xb_main.c` = the printer (display, knob/touch, USB, LEDs, error
  screen, quit); `port/host_main.c` = the PC test; `port/controls.c` = mouse, keyboard and the
  double tap to keys and turning, the same code on the printer, the PC and qemu.
- USB host (xBuddy only): `platform/xbuddy/usb.c` on TinyUSB (`third_party/tinyusb`, the
  subset of ZX_Spectrum_Emulator's copy the build uses, `platform/xbuddy/tusb_config.h`).
- Data: `tools/duke_pack.py` turns the GRP into a pack of 4 KB blocks (zero / raw / deflate /
  left out), with the maps of `MAP` only and the tiles of `tools/tiles.txt` in order while
  they fit. Read back by `duke_port.c` (zlib inflate, `third_party/zlib`, 3 RAM slots).
- Flash cache: next-hack's engine writes tables and level data into the MCU's flash at run
  time. The same firmware ELF runs under `qemu-arm-static` (entry `xb_cachegen_entry`, Linux
  system calls) and records them (`tools/cachegen.txt`); the pack carries that image and the
  printer only compares (verify mode). Never write flash.
- Generated from the user's GRP into `build/gen/`, never committed: `con_file.h`, `con_defs.h`
  (`tools/compilecons.c` + `gen_con.py`), `tables.h` (`gen_tables.py`), `level_defs.h`
  (`gen_level.py`: MAXSECTORS/MAXWALLS of the map).

## Build flow (`make GRP=... bbf`, ~30 s with -j16)

1. `build/gen/*.h` from the GRP; `build/duke-xbuddy.elf`, `build/duke-xl.elf` (renderer -O2,
   game logic -Os).
2. `tools/make_data.py` per image: pack for a guessed cache size -> cachegen record -> if
   the cache came out another size, pack and record again -> pack + cache -> verify runs under
   qemu (`tools/cachegen.txt`, `tools/host_test/{eol,die,tour,knob,weapon,mouse,keyboard,jump,colours}.txt`) with the pack read-only:
   every store must match, stack and heap must fit. Work files in `build/<image>-data.work/`.
3. `tools/attach_data.py` appends the pack after the image (header `DUKE3D-DATA-HDR!`);
   `tools/pack_bbf.py` writes the five `.bbf` files.

## Tests

```bash
cd prusa_duke3d
G=path/to/DUKE3D.GRP              # shareware 1.3d, sha256 f943d0c2e2a0...18d6
make -j16 GRP=$G bbf              # incl. the qemu verify runs; log the output, don't pipe it into head
make -j16 GRP=$G host-test        # build/host/<test>.log, <test>-sheet.png
make -j16 GRP=$G HOST_PACK=build/xbuddy-data.work/data-nocache.pack host-test  # the printer's tiles
make unit-test                    # no GRP needed: board logic, the colours' byte order
```

Scripts (`port/script.c`): `FRAME KEYS [shot NAME] [cmd eol|tour|die|give] [turn N] [mouse
DX,DY,WHEEL,BUTTONS] [kbd MODS,KEY...] [ang A] [weapon W] [ammo N] [air 0|1] [menu 0|1]
[rgb X,Y,RRGGBB]`,
frames of a virtual 33 ms, keys as in `port/duke_port.h` joined by `+` (names in
`key_names[]`; they pass `port/controls.c` like the knob's and touch's, so two short `UP`s
jump). `cmd eol` ends the level, `cmd die` kills the player, `cmd give` hands over a shotgun,
`cmd tour` visits every sector (4 views, a shot every 16 views, inflates logged). `turn N`
turns the knob by N per frame (65536 = 360 degrees, + = left) until the next step; `mouse` /
`kbd` send one USB report (hex HID codes for `kbd`). Checks stop the test unless the player
faces A (0-2047), holds weapon W, has N of its ammo, is in the air or not, a menu is shown or
not, the picture's pixel X,Y has the colour RRGGBB (6 bits per colour count). Pictures and `rgb`
come from the bytes the printer sends to the display (`xb_lcd_pixels()`), decoded as the display
does.
Host test: ASan/UBSan (UBSan stops at its first error), the pack read-only,
0x40000000-0x41FFFFFF no-access (SAFETY.md 14).

## Done in 0.1.0

Pack format fixed, SRAM fitted (`XB_SLOTS` 3), `make bbf`, tile tiers and flash budget, the
verify runs, engine fixes found by the tour and ASan (CHANGELOG), death restarts the level,
the level's exit starts E1L1 again, QUIT restarts into the bootloader, save/load/options
saving and multiplayer greyed out, the menu background in the pack, SAFETY greps over
`engine/` and `port/`, two clean builds byte-identical.

## Done in 0.1.1

The knob turns the player: `CONTROL_GetInput()` asked the port once per axis and the first ask
took the knob's turn (`engine/game/control.c` now reads all axes at once); the port sums the
knob until a game tic takes it. Script options `turn`, `ang`; test `knob` (host and qemu).

## Done in 0.1.2

The touch tap switched the inventory item: next-hack's key 0x0800 is `]` (Inventory_Right),
next weapon is 0x4000 (`'`). The key bits in `port/duke_port.h` are now named after their Duke
binding. `port/nh/main.h` sets `BOARD` to next-hack's gamepad explicitly (before, the
`#if BOARD == BOARD_THEGAMEPAD_ARDUINONANOMATTER` tests held only because `boards.h` was not
included: 0 == undefined; same binary). Engine fix: `gotweapon[-1]` on open / inventory keys.
The host test stops at the first UBSan error. Test `weapon`, script `cmd give`, `weapon W`.

## Done in 0.2.0

USB host on the xBuddy's USB-A port (`platform/xbuddy/usb.c`, TinyUSB from
ZX_Spectrum_Emulator, which runs on an MK4: keyboard and flash drive): mice and keyboards in
the boot protocol, through one hub; port power PD8 as the official firmware, its over-current
flag PD9 switches the port off for good (error screen). `port/controls.c`: the mapping
(README.md, Controls), the double tap forward = jump, wheel steps that wait until the game
takes a weapon key (`xb_weapon_ready()`: a press during a weapon change is lost), buttons and
keys held across a menu switch ignored until let go. `getAnalogInput()` passes a turn beyond
the engine's 127 * 2 per tic on to the next tics. 960 B of SRAM from `lcd.c`'s fill buffer
(a row now goes in 160-pixel pieces). Tests `mouse`, `keyboard`, `jump` (host and qemu).

## Done in 0.2.1

Red and blue were swapped on the display (first seen on the XL). Pixels go out as B, G, R
(`platform/xbuddy/lcd.c`; Prusa's `ili9488.cpp` with the same MADCTL / COLMOD), the engine's
palette is B, G, R, 0 (`setbrightness()`), and `xb_set_palette()` swapped them for a display that
takes R, G, B. Now nothing is swapped. How it was confirmed: PALETTE.DAT in the released pack is
R, G, B; the released XL image under qemu draws the photographed moment, and its colours match the
photo only with red and blue exchanged; the released XL and MK4 `.bbf` files show the photo's
colours on prusa_carma's emulated board (`tools/printer/boot_test.py`, whose display decodes
B, G, R), 0.2.1's the right ones, all else equal. Tests: `colour_test` in `make unit-test`,
`colours` (host and qemu).

The `.bbf` files for the release `duke-v0.2.1` (22 Dec 2026) were built without the GRP, from the
0.2.0 release: its pack holds the ART files (less the tiles left out), E1L1.MAP and the palettes,
`con_file.h`'s arrays lie in the image where a build with arrays of the same size puts them. 0.2.0
rebuilt that way is byte-identical to all five released files. The left-out tiles' pixels are not
in the release, so the packer had to skip them; from the GRP it may put another enemy view or two
into the 640-704 B gained (XL: tiles 1726, 1727, 1745), so a 0.2.1 built from the GRP can differ
from these files.

## Next steps

1. **Stuck crouch** (first printer report of 0.2.0): the player sometimes stays crouched; some
   key presses, sometimes a right click, stand him up. Crouch comes only from the mouse's middle
   button, C and left Ctrl (`port/controls.c`, which keeps just the last report of each
   device); the engine's key state follows the bit (`engine/game/keyboard.c` `keyhandler()`;
   nothing else sets a key down). Neither latches. Two leads:
   - Duke's own rule: the eye stays 4 units under the lowest ceiling within the player's
     radius (`player.c`: `getzrange(..., 163L, ...)`, `p->posz = cz+(4<<8)`), and a door's
     auto-close timer waits only while the player is inside the door's sector (`actors.c`,
     SE 10 "door auto close"). At the door's edge it closes onto him and keeps him low until
     he walks away or opens it (right click); turning does not help. Duke reopens a door that
     squeezes the player only when he stands in the door's sector (`player.c`,
     `isanunderoperator()`); fix idea (`#ifdef XBUDDY`): the same for the sector
     `getzrange()` gives as the ceiling (`hz`).
     Half-open doors and vents keep him low too (vanilla).
   - A lost "released" report (low-speed devices behind the hub): crouch stays until that
     device's next report (for the mouse: the next movement). Fix idea: SET_IDLE so a keyboard
     resends its state (e.g. every 100 ms); count transfer errors in the log.
   To tell them apart: next to doors or in vents? Does turning the mouse, or tapping any key,
   stand him up at once?
2. Tune from players' reports: mouse turning speed (`CONTROLS_MOUSE_TURN`), the double tap's
   timing (`TAP_MS`, `GAP_MS` in `port/controls.c`), fps (the log ring prints it every 5 s; it
   shows on the error screen only).
3. If a mouse's wheel or side buttons don't work in the boot protocol: the report protocol
   with a report descriptor parser (ZX_Spectrum_Emulator's `hidpad.c` parses gamepads).
4. XL: its USB-A port (power PF13, over-current PG8 in Prusa's `hwio_pindef_XL.h`; PF13 and
   PG7 are on the unit test's never-touch list for the safe state), then link TinyUSB there.
   0.2.0 runs on the XL (Dec 2026, photo `../images/duke3d_xl.jpg`, red and blue still swapped).
5. A larger picture: wanted later; options and costs in DETAILS.md, Resolution.
6. Beeper effects: `xb_sound()` in `port/xb_main.c` is a stub.
7. Speed if needed: more raw tiles cost flash; fewer inflates per frame need RAM for slots
   (DETAILS.md, Memory).
8. Other maps (`MAP=E1L2`...): untested. The new-game fallback in `premap.c` `enterlevel()`
   goes to E1L1, `tools/cachegen.txt` starts E1L1, and `genspriteremaps()` keeps the palette
   lookups E1L1 uses only.
9. Licence: `BUILDLIC.TXT` (Ken Silverman) for `engine/buildengine/`; confirm with Kerny.

## Controls (plan Dec 2026, built in 0.2.0)

A USB mouse + the touch screen are the main controls; the knob stays as the fallback for
players without a mouse (the owner's choice after the first printer test). Printer test of
0.2.0: a mouse and a keyboard through a USB hub play best; touch and knob work too.

| Need | Action | Knob + touch | Mouse (+ touch) | Keyboard |
|---|---|---|---|---|
| must | walk forward / backward | touch, left half | touch, left half | W / S, arrows |
| must | turn | knob | mouse | arrows |
| must | fire | knob click | left button | right Ctrl |
| must | open / use: doors, switches, lifts, the level's exit | knob click, with fire | right button | E |
| must | jump: ledges, crates | double tap forward | double tap forward | space |
| must | crouch: vents, low passages, diving | - | middle button | C, left Ctrl |
| should | strafe | - | - | A / D |
| should | next / previous weapon | touch, right half tap: next | wheel | `'` / `;` |
| should | run | always on | always on | Shift: walk |
| nice | use an inventory item: medkit, steroids, night vision, holoduke, jetpack | - | side buttons: use, next | Enter, `]` |
| nice | map, look up / down, quick kick, turn around | - | - | Tab: map |

Aiming: auto-aim is on (`ud.auto_aim` 2), so mouse forward / back does nothing in the game
(menus: up / down). Nobody has played E1L1 through on this port (the tests end it with `cmd
eol`), so where it needs jump or crouch is not known.

Ideas kept on file:

- Crouch and strafe for knob players: touch buttons in the strip left of the picture (the
  GT911 reports 2 points at once, `platform/xbuddy/touch.c`, so walking and crouching work
  together). `platform/xbuddy/input.c` is shared board code with unit tests: add a raw-points
  path rather than changing its zones.
- Mouse forward / back: look up / down, or walk as in Duke's own mouse setup.
- Mouse sensitivity in the game's menu (today `CONTROLS_MOUSE_TURN` = 20 per count).
- A visible touch joystick strip (picture at x 160-479, a 160x320 strip on the left, same push
  time); a fullscreen picture (DETAILS.md, Resolution).

## Top-level README

The games table there has a row for this folder (version, where it was tested), added at the
merge into main; keep it in step with a release when the owner asks (AGENTS.md: this
folder's work does not edit the top-level README otherwise).
