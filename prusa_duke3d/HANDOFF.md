# HANDOFF: prusa_duke3d

Branch `prusa_duke3d` (pushed to origin, not merged to main). Version 0.1.0 (`VERSION`):
**first playable build, E1L1, never run on a printer.** Read AGENTS.md (rules), DETAILS.md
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
   qemu (`tools/cachegen.txt`, `tools/host_test/{eol,die,tour}.txt`) with the pack read-only:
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

Scripts (`port/script.c`): `FRAME KEYS [shot NAME] [cmd eol|tour|die]`, frames of a virtual
33 ms, keys as in `port/duke_port.h` joined by `+`. `cmd eol` ends the level, `cmd die` kills
the player, `cmd tour` visits every sector (4 views, a shot every 16 views, inflates logged).
Host test: ASan/UBSan, the pack read-only, 0x40000000-0x41FFFFFF no-access (SAFETY.md 14).

## Done in 0.1.0

Pack format fixed, SRAM fitted (`XB_SLOTS` 3), `make bbf`, tile tiers and flash budget, the
verify runs, engine fixes found by the tour and ASan (CHANGELOG), death restarts the level,
the level's exit starts E1L1 again, QUIT restarts into the bootloader, save/load/options
saving and multiplayer greyed out, the menu background in the pack, SAFETY greps over
`engine/` and `port/`, two clean builds byte-identical.

## Next steps

1. Run it on a printer (ask Kerny): what is shown, fps, knob direction and feel, touch.
   The log ring (`xb_printf`) prints fps and free stack every 5 s; it shows on the error
   screen only.
2. Controls: jump and crouch are not mapped (E1L1 may need them); strafe neither.
   `platform/xbuddy/input.c` is shared board code with unit tests.
3. Beeper effects: `xb_sound()` in `port/xb_main.c` is a stub.
4. Speed if needed: more raw tiles cost flash (136 B free); fewer inflates per frame need
   RAM for slots (heap 2.1 KB free).
5. Other maps (`MAP=E1L2`...): untested. The new-game fallback in `premap.c` `enterlevel()`
   goes to E1L1, `tools/cachegen.txt` starts E1L1, and `genspriteremaps()` keeps the palette
   lookups E1L1 uses only.
6. Licence: `BUILDLIC.TXT` (Ken Silverman) for `engine/buildengine/`; confirm with Kerny.

## Suggested row for the top-level README games table

```
| [prusa_duke3d](prusa_duke3d/) | Duke Nukem 3D E1L1 (next-hack's 256 KB RAM port), not tried on a printer | 0.1.0 | playable on PC/qemu |
```
