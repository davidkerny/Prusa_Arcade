# HANDOFF: prusa_duke3d

Branch `prusa_duke3d` (pushed to origin, not merged to main). Version 0.1.1 (`VERSION`):
**playable build, E1L1.** 0.1.0 ran on Kerny's printer: the picture is smooth enough, but the
knob did not turn the player (fixed in 0.1.1, not yet tried on a printer). Read AGENTS.md
(rules), DETAILS.md (numbers) and SAFETY.md (claims and their checks) too.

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
   qemu (`tools/cachegen.txt`, `tools/host_test/{eol,die,tour,knob}.txt`) with the pack read-only:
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

Scripts (`port/script.c`): `FRAME KEYS [shot NAME] [cmd eol|tour|die] [turn N] [ang A]`,
frames of a virtual 33 ms, keys as in `port/duke_port.h` joined by `+`. `cmd eol` ends the
level, `cmd die` kills the player, `cmd tour` visits every sector (4 views, a shot every 16
views, inflates logged). `turn N` turns the knob by N per frame (65536 = 360 degrees, + = left)
until the next step; `ang A` stops the test unless the player faces A (0-2047).
Host test: ASan/UBSan, the pack read-only, 0x40000000-0x41FFFFFF no-access (SAFETY.md 14).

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

## Next steps

1. Run 0.1.1 on a printer (ask Kerny): knob direction (clockwise should turn right) and feel,
   fps. The log ring (`xb_printf`) prints fps and free stack every 5 s; it shows on the error
   screen only.
2. Controls (Kerny asked: a USB mouse, or a virtual joystick on the left with the picture
   moved right?). Jump, crouch, strafe and use are not mapped yet. Plan, in this order:
   - Touch strip: picture at x 160-479 (same push time), the 160x320 strip on the left:
     a walk/strafe stick and jump / crouch / use buttons; the right hand stays on the knob
     (turn, fire). The GT911 reports up to 2 points (`platform/xbuddy/touch.c`), so the stick
     and a button work together. `platform/xbuddy/input.c` is shared board code with unit
     tests: add a raw-points path rather than changing its zones.
   - USB mouse / keyboard: `ZX_Spectrum_Emulator/` has a TinyUSB host for xBuddy (OTG_HS with
     the internal FS PHY on PB14/PB15, port power PD8 low = on, off 200 ms after reset like
     the official firmware), not yet tried on a printer either. Costs flash (tiles drop out:
     72-80 B free) and some RAM (SRAM 98.9 % used; slave-mode buffers could go to CCM, stack
     peak 37.8 of 41.5 KB). New peripherals: SAFETY.md claim 11 and its greps change.
   - Fullscreen: 2x the SPI time (DETAILS.md, Speed); maybe an option.
3. Beeper effects: `xb_sound()` in `port/xb_main.c` is a stub.
4. Speed if needed: more raw tiles cost flash (72-80 B free); fewer inflates per frame need
   RAM for slots (heap 2.1 KB free).
5. Other maps (`MAP=E1L2`...): untested. The new-game fallback in `premap.c` `enterlevel()`
   goes to E1L1, `tools/cachegen.txt` starts E1L1, and `genspriteremaps()` keeps the palette
   lookups E1L1 uses only.
6. Licence: `BUILDLIC.TXT` (Ken Silverman) for `engine/buildengine/`; confirm with Kerny.

## Suggested row for the top-level README games table

```
| [prusa_duke3d](prusa_duke3d/) | Duke Nukem 3D E1L1 (next-hack's 256 KB RAM port) | 0.1.1 | ran on a printer (0.1.0) |
```
