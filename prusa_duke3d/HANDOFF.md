# HANDOFF: prusa_duke3d

Branch `prusa_duke3d` (pushed to origin, not merged to main). Version 0.0.2 (`VERSION`),
**work in progress: the tree does not build a .bbf right now** (details below). Read
AGENTS.md (rules) and DETAILS.md (size numbers) too.

## Approach

- Engine: next-hack's MGM240_DukeNukem3D (`3bc80aa`, GPL v3, Chocolate Duke3D based, runs in
  256 KB RAM). Vendored in `engine/buildengine/` (Build engine) and `engine/game/`; our edits
  are under `#ifdef XBUDDY`. `engine/mgm240_port/` = his board layer, reference only, not built.
  (The dir is not called `engine/build/` because the repo-level .gitignore ignores `build/`.)
- `port/nh/*.h` + `port/duke_port.c` replace his `Port/` API (external flash, internal-flash
  cache, display buffer, gamepad, sound, CRC) on any platform; `port/duke_port.h` = the
  platform hooks.
- `port/host_main.c` = PC build (ASan/UBSan), driven by a frame script (`port/script.c`;
  scripts `tools/host_test/e1l1.txt`, `tools/cachegen.txt`, format `frame keys [shot name]`).
- `port/xb_main.c` = printer side (display, knob/touch, beeper, LEDs, error screen). The SAME
  ELF also runs under `qemu-arm-static` (entry `xb_cachegen_entry`, Linux syscalls) as
  **cachegen**: it plays `tools/cachegen.txt` and records next-hack's "internal flash" cache
  (tables and level data his engine writes into flash at run time) at the exact addresses
  the printer will use. The pack carries that image precomputed; the firmware only compares,
  never writes flash (repo rule: no flash programming).
- Data: `tools/duke_pack.py` GRP -> pack: GRP image in 4 KB blocks (zero blocks cost
  nothing, raw or deflate), VOCs dropped, only `MAP` (default E1L1), optional `--tiles`
  subset from the host test's tile-use log, then the cachegen image (`--cache`). Read back by
  `duke_port.c` with zlib inflate (`third_party/zlib`, inflate only, `Z_SOLO`, static arena)
  and `XB_SLOTS` decompressed 4 KB blocks in RAM.
- Generated from the user's GRP into `build/gen/`, never committed: `con_file.h`
  (`tools/compilecons.c` + `gen_con.py`, from GAME.CON), `tables.h` (`gen_tables.py`).
- `platform/xbuddy/xbuddy.ld`: data header `DUKE3D-DATA-HDR!` (`duke_data_header`); the pack
  gets appended after the image. Board layer otherwise = prusa_wolf3d's.

## Reached (PROGRESS.md, before the last refactor)

- 17:51 host build runs under ASan/UBSan: title + main menu render correctly; con_file.h and
  tables.h generators work.
- 18:14 the ARM firmware ELF runs under qemu-arm (cachegen mode, stack in CCM as on the
  board): menus and E1L1 render the same as on the host. Link then: flash 755 KB code,
  SRAM 173 KB, CCM 37 KB + stack.
- Game logic at `-Os` (renderer and game.c stay `-O2`): flash code 576 KB. Cachegen ran to
  the end of its script (frame 1170); flash cache image 803 KB.

## Current state (checked 8 Dec, 22:50)

The previous agent stopped mid-change (auth error) while switching the pack from raw blocks
to deflate-compressed blocks in `duke_port.c`:

1. `make GRP=... host-test` FAILS at frame 0: `Error: File  is not a GRP archive` (the engine
   doesn't find the GRP in the pack). Most likely `duke_pack.py` and the new reader in
   `duke_port.c` disagree on the format (block table entry = `pack offset << 2 | kind`,
   kinds 0 zero / 1 raw / 2 deflate / 3 0xFF). Compare the layout comment at the top of
   `duke_port.c` with what `duke_pack.py` writes.
2. ARM link: **SRAM overflow by 4928 B** (201 280 of 196 352 B) after adding the inflate
   arena (7.3 KB) and `XB_SLOTS` (4 x 4 KB) block cache. Flash 586 KB, CCM 37.6 KB.
   Options: move `z_arena` + the slots to CCM (CPU-only access, fine), XB_SLOTS 3 (one
   variant linked at 188 984 B = 96 %), or trim next-hack buffers.
3. The Makefile has no `bbf` rule yet (`all: bbf` but nothing defines it). To write:
   cachegen under qemu -> `duke_pack.py --tiles ... --cache ...` -> attach after the .bin
   (as prusa_wolf3d `tools/attach_data.py`, magic `DUKE3D-DATA-HDR!`) -> size check against
   1919 KB -> `pack_bbf.py` for the 5 printers.
4. `make unit-test`: board code unchanged apart from the linker script; rerun anyway.

## Next steps (in order)

1. Fix host-test (pack format); contact sheet through E1L1 (look at it); tile-use log.
2. Fit SRAM (see 2).
3. `bbf` rule + attach tool; total (code ~590 KB + cache ~803 KB + pack) must be <= 1919 KB.
   If not: deflate the cache image too, cut tiles with the tile-use log.
4. Two clean builds = identical sha256. Then VERSION 0.1.0.
5. Docs: README status, DETAILS memory table, SAFETY greps extended to `engine/` and `port/`
   (claim 8 no saves: next-hack saves games/options to flash -> must be no-ops), CHANGELOG.
6. Licence: `BUILDLIC.TXT` (Ken Silverman) for `engine/buildengine/`; confirm with Kerny.
7. Never run on a real printer: ask Kerny for what is shown, fps feel, knob direction, touch.

## Resume

```bash
cd prusa_duke3d
G=path/to/DUKE3D.GRP              # shareware 1.3d, sha256 f943d0c2e2a0...18d6
make -j16 GRP=$G host-test        # build/host/run.log, build/host/contact-sheet.png
make -j16 GRP=$G build/duke-xbuddy.elf
make unit-test
```

Shareware GRP: `3dduke13.zip` (archive.org/download/3dduke13/3dduke13.zip), the inner
`DN3DSW13.SHR` is a zip. Cachegen needs `qemu-arm-static`.

## Suggested row for the top-level README games table

```
| [prusa_duke3d](prusa_duke3d/) | Duke Nukem 3D (next-hack's 256 KB RAM port), in progress | 0.0.2 | WIP |
```
