# HANDOFF: prusa_duke3d

Branch `prusa_duke3d` (pushed to origin, not merged to main). Version 0.1.2 (`VERSION`):
**playable build, E1L1.** 0.1.0 ran on a printer: the picture is smooth enough, but the knob
did not turn the player (fixed in 0.1.1) and the weapon tap switched the inventory item (fixed
in 0.1.2); 0.1.1 and 0.1.2 not yet tried on a printer. Read AGENTS.md (rules), DETAILS.md
(numbers) and SAFETY.md (claims and their checks) too.

## Approach

- Engine: next-hack's MGM240_DukeNukem3D (`3bc80aa`, GPL v3, Chocolate Duke3D based, runs in
  256 KB RAM), vendored in `engine/buildengine/` (Build engine) and `engine/game/`; our edits
  are under `#ifdef XBUDDY`. `engine/mgm240_port/` = his board layer, reference only.
  (Not `engine/build/`: the repo-level .gitignore ignores `build/`.)
- `port/nh/*.h` + `port/duke_port.c` replace his `Port/` API (external flash, internal-flash
  cache, display buffer, gamepad, sound, CRC) on any platform; `port/duke_port.h` = the
  platform hooks. `port/xb_main.c` = the printer (display, knob/touch, LEDs, error screen,
  quit); `port/host_main.c` = the PC test.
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
   qemu (`tools/cachegen.txt`, `tools/host_test/{eol,die,tour,knob,weapon}.txt`) with the pack read-only:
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
make unit-test
```

Scripts (`port/script.c`): `FRAME KEYS [shot NAME] [cmd eol|tour|die|give] [turn N] [ang A]
[weapon W]`, frames of a virtual 33 ms, keys as in `port/duke_port.h` joined by `+` (names in
`key_names[]`). `cmd eol` ends the level, `cmd die` kills the player, `cmd give` hands over a
shotgun, `cmd tour` visits every sector (4 views, a shot every 16 views, inflates logged).
`turn N` turns the knob by N per frame (65536 = 360 degrees, + = left) until the next step;
`ang A` / `weapon W` stop the test unless the player faces A (0-2047) / holds weapon W.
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

## Next steps

1. Run 0.1.2 on a printer: knob direction (clockwise should turn right) and feel, the weapon
   tap, fps. The log ring (`xb_printf`) prints fps and free stack every 5 s; it shows on the
   error screen only.
2. Controls: mouse + touch, the knob as the fallback (Controls plan below).
3. A larger picture: wanted later; options and costs in DETAILS.md, Resolution.
4. Beeper effects: `xb_sound()` in `port/xb_main.c` is a stub.
5. Speed if needed: more raw tiles cost flash; fewer inflates per frame need RAM for slots
   (DETAILS.md, Memory).
6. Other maps (`MAP=E1L2`...): untested. The new-game fallback in `premap.c` `enterlevel()`
   goes to E1L1, `tools/cachegen.txt` starts E1L1, and `genspriteremaps()` keeps the palette
   lookups E1L1 uses only.
7. Licence: `BUILDLIC.TXT` (Ken Silverman) for `engine/buildengine/`; confirm with Kerny.

## Controls plan (Dec 2026, after the first printer test)

A USB mouse + the touch screen are the main controls; the knob stays as the fallback for
players without a mouse.

What a player needs, and what 0.1.2 has:

| Need | Action | 0.1.2 |
|---|---|---|
| must | walk forward / backward | touch, left half |
| must | turn | knob |
| must | fire | knob click |
| must | open / use: doors, switches, lifts, the level's exit | knob click, with fire |
| must | jump: ledges, crates | - |
| must | crouch: vents, low passages, diving | - |
| should | strafe | - (`XK_LEFT` / `XK_RIGHT`) |
| should | next / previous weapon | touch, right half tap: next |
| should | run | always on |
| nice | use an inventory item: medkit, steroids, night vision, holoduke, jetpack | - (`XK_INVNEXT`, `XK_ENTER`) |
| nice | map, look up / down, quick kick, turn around | - (aiming: auto-aim is on, `ud.auto_aim` 2) |

Nobody has played E1L1 through on this port (the tests end it with `cmd eol`), so where it
needs jump or crouch is not known.

Proposed mapping, to try and then tune:

- Mouse: left / right = turn (the knob's yaw axis); left button = fire; right = open / use;
  wheel = next / previous weapon; middle = jump; forward / back = nothing at first (or look
  up / down, or walk as in Duke's own mouse setup).
- Touch: left half top / bottom = walk (as now); crouch (held) and jump buttons in the strip
  left of the picture, for knob players too; the GT911 reports 2 points at once
  (`platform/xbuddy/touch.c`), so walking and crouching work together; right half tap = next
  weapon. `platform/xbuddy/input.c` is shared board code with unit tests: add a raw-points
  path rather than changing its zones.
- Knob: as now (turn, click = fire + open, held 1 s = menu, 10 s = bootloader).
- USB keyboard through a hub: almost free once the USB host is in; Duke's own keys
  (`engine/game/_functio.h`).

Implementation notes:

- USB host: reuse `ZX_Spectrum_Emulator/` (TinyUSB; OTG_HS with the internal FS PHY on
  PB14/PB15; port power PD8, low = on, off 200 ms after reset like the official firmware). It
  runs on a printer (Dec 2026: a USB keyboard and the USB drive work; mouse not reported). Cost
  and where the bytes could come from: DETAILS.md, Memory.
- Engine: 16 key bits reach the game (`port/duke_port.h` -> `engine/game/keyboard.c`); a
  keyboard needs whole scancodes (`set_KB_KeyDown()`). Mouse X goes where the knob goes
  (`getAnalogInput()` in `port/duke_port.c`, 65536 = 360 degrees).
- New peripherals (OTG_HS clock, PB14/PB15, PD8): SAFETY.md claim 11 and its greps.
- Kept on file: a visible touch joystick strip (picture at x 160-479, a 160x320 strip on the
  left, same push time); a fullscreen picture (DETAILS.md, Resolution).

## Suggested row for the top-level README games table

```
| [prusa_duke3d](prusa_duke3d/) | Duke Nukem 3D E1L1 (next-hack's 256 KB RAM port) | 0.1.2 | ran on a printer (0.1.0) |
```
