# HANDOFF: prusa_duke3d

## State

Version 0.0.1 (`VERSION`). Branch `prusa_duke3d` of prusa_arcade. Scaffold only.

| Check | Result |
|---|---|
| `make bbf` | 5 `.bbf` (board test stub `port/main.c`); xBuddy flash 18.6 KB, SRAM 3.8 KB |
| reproducibility | two clean builds: byte-identical `.bbf` (arm-none-eabi-gcc 16.2.0) |
| `make unit-test` | OK (prusa_wolf3d's board tests, unchanged) |
| SAFETY.md greps | all pass as stated (over `platform port`, the compiled code) |
| `make GRP=... grp-report` | numbers in DETAILS.md |
| printer | never run |

What is in the folder:

- `platform/xbuddy/`, `third_party/cmsis/`, `tools/pack_bbf.py`, `tools/unit_test/`: copied
  from prusa_wolf3d; changes: linker data header `DUKE3D-DATA-HDR!` (`duke_data_header`),
  `pack_bbf.py` names/prerelease tag.
- `engine/buildengine/` (Build engine) and `engine/game/` (game code, audiolib, OPL2 MIDI):
  next-hack `3bc80aa` Engine/src and Game/src, unchanged except two removed generated-data
  files (`game/con_file.h`, `buildengine/tables.h`).
- `engine/mgm240_port/`: next-hack's MGM240 board layer, reference only, never compiled.
- `tools/mcugrpcvt.py`, `tools/duke13d_file_list.py`: next-hack's GRP converter (reorders
  the GRP for memory-mapped access, needs `mido`).
- `tools/grp_report.py`: our size report.

## Key decision (open, ask Kerny)

Storage: the full shareware episode doesn't fit in 1919 KB (DETAILS.md). Default chosen:
**one level per build (E1L1 first)**, map + the tiles actually drawn, no digitized sounds,
music later. Alternatives: per-column tile compression to squeeze more levels in; external
flash (forbidden by the repo rules); USB stick (too slow for the renderer, no RAM for a
cache).

## Next steps

1. PC host build of the engine (next-hack builds it on Windows with Code::Blocks: its
   `WIN32` paths are a start): GRP from a file, SDL-less frame dump, scripted input through
   E1L1. Add a tile-use log -> the real per-level tile set.
2. Generators replacing the removed files: `tables.h` from TABLES.DAT (+ the computed
   sqrtable/shlookup/reciptable), `con_file.h` from GAME.CON via next-hack's
   `Tools/CompileCons` (in `../ref/MGM240_DukeNukem3D`, not vendored yet).
3. Data pack tool: GRP -> level subset in next-hack's memory-mapped layout, attached after
   the firmware like prusa_wolf3d's `attach_data.py`; size check against 1919 KB.
4. Port layer on the xBuddy board: 320x240 frame buffer push (centred), knob/touch ->
   Duke controls (doom's scheme), timer, beeper music; drop radio/multiplayer, FatFs,
   console heap; savegames/options to RAM only (SAFETY claim 8).
5. RAM fit: link and compare with 191.75 KB SRAM + 64 KB CCM; big CPU-only tables to CCM.
6. Licence: get `BUILDLIC.TXT` (Ken Silverman) into `engine/buildengine/`; confirm with Kerny
   that the GPL v3 + BUILD notice mix is acceptable for the repo.

## Resume

```bash
cd prusa_duke3d
make unit-test && make bbf
make GRP=../../data/duke3d_sw/DUKE3D.GRP grp-report
```

## Suggested row for the top-level README games table

```
| [prusa_duke3d](prusa_duke3d/) | Duke Nukem 3D (next-hack's 256 KB RAM port), in progress: board test only | 0.0.1 | scaffold |
```
