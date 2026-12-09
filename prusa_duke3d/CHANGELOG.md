# Changelog

## 0.1.2 (the weapon tap switches weapons)

- Touch, right half tap switched the inventory item, not the weapon: next-hack's key 0x0800 is
  `]` (Inventory_Right); the tap now sends 0x4000 (`'`, Next_Weapon). The key bits in
  `port/duke_port.h` are named after their Duke binding; `port/nh/main.h` sets `BOARD` to
  next-hack's gamepad explicitly (it held only because `boards.h` was not included; same
  binary).
- Engine fix (`#ifdef XBUDDY`): the weapon-change code read `gotweapon[-1]` on the open and
  inventory keys (every knob click). UBSan reported it in the `e1l1` host test, which did not
  stop on UBSan errors; now it does.
- Tests: `weapon` (the inventory key keeps the weapon, next / previous weapon switch) in
  `host-test` and the qemu verify runs; script command `give` (a shotgun), option `weapon W`.
- Docs: controls plan (USB mouse + touch, the knob as the fallback; what a player needs) in
  HANDOFF.md; options for a larger picture and where new bytes come from in DETAILS.md.
- Flash: 120-216 B free, 787-788 of 1605 tiles.

## 0.1.1 (the knob turns the player)

- 0.1.0 ran on a printer (first report): the picture is smooth enough, but turning the knob
  did not turn the player. `CONTROL_GetInput()` asked the port once per axis and the first
  ask took the knob's turn, so the turning axis always got 0; a frame without a game tic lost
  its turn too. Now all axes are read at once (`engine/game/control.c`, `#ifdef XBUDDY`) and
  the port adds up the knob until the engine takes it: the player turns exactly as far as the
  knob (6 degrees per detent).
- Scripts: `turn N` (the knob per frame), `ang A` (the test stops unless the player faces A).
  New test `knob` in `host-test` and in the qemu verify runs of `make bbf`.
- Flash: 72-80 B free, 786-789 of 1605 tiles.

## 0.1.0 (first playable build, not tried on a printer yet)

- `make GRP=... bbf`: a `.bbf` per printer with E1L1 of your GRP. Firmware + data pack (tiles
  in the order of `tools/tiles.txt` while they fit the flash, `tools/make_data.py`) + next-hack's
  flash cache recorded under qemu-arm (the printer only compares it). `tools/attach_data.py`,
  `tools/gen_level.py` (MAXSECTORS/MAXWALLS of the map).
- Pack: 4 KB blocks, zero / raw / deflate / left out; 3 inflated blocks cached in RAM
  (`XB_SLOTS`); raw tiles (big floors, sky, the most used floors) read in place.
- Fits the RAM: SRAM 194216 of 196352 B; CCM 24 KB + the stack (41.5 KB, peak 37.8 KB under qemu).
- Engine fixes (`#ifdef XBUDDY`): MAXTILES 4096, the 1.3d CON's FRAMEEFFECT1 (3999) was read
  out of bounds; `freeableSprites` as bytes (tempdata ran out); `pushmove()` read the wall past
  a sector's last; `grouscan()` ran off the slope lookup table at grazing angles; a mirror with
  nothing behind it read bunch -1; the map view marked sector -1; `slopevlin()` on 64-bit
  hosts; `scansector()` stops at MAXWALLSB; actor views left out of the pack show the front
  view.
- Game: after a death the level is loaded again (no savegame: was an endless loop); the exit
  of the level (or a secret one) starts E1L1 again; main menu > QUIT restarts into the
  bootloader (was the error screen); SAVE GAME, LOAD GAME, SAVE OPTIONS and MULTIPLAYER are
  greyed out; the menu background (BIGHOLE) is in the pack.
- Tests: host-test scripts `eol`, `die`, `tour` (every sector, 4 views each), `quit`; the host
  test maps the pack read-only and 0x40000000-0x41FFFFFF no-access. `make bbf` runs the
  firmware under qemu in the printer's verify mode (cache script, level end, death, tour) with
  the pack and flash cache read-only.
- SAFETY.md: greps cover `engine/` and `port/`; claims 14 (the game data's virtual addresses
  are the STM32's peripheral space) and 15 (the cachegen entry).

## 0.0.2 (work in progress, does not build a .bbf)

- Engine port layer (port/), PC host build, qemu-arm cachegen, CON/tables generators,
  data pack tool, zlib inflate. State and open problems in HANDOFF.md.

## 0.0.1 (scaffold)

- Folder created: board layer from prusa_wolf3d, next-hack's Duke3D engine sources vendored
  (not built), board test firmware (`port/main.c`), GRP size report, plan in DETAILS.md.
