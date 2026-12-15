# Upstream sources

Vendored unmodified in the first commit of `prusa_carma`; every later change is marked
`#ifdef PRUSA_CARMA` (or listed in CHANGELOG.md), so `git log -p engine/` shows our edits.

| Path | Upstream | Commit | Licence |
|---|---|---|---|
| `engine/dethrace/` | <https://github.com/dethrace-labs/dethrace> `src/` | `776c14c9c628318a912ef3e16bdeb28d72d5d956` (2026-12-14) | GPL v3 (`engine/dethrace/LICENSE`); its README adds: non-commercial use, only with assets from an owned copy of Carmageddon |
| `engine/brender/` | <https://github.com/dethrace-labs/BRender-v1.3.2> (submodule of the above) | `d874c6f7946ba7aaf492928b212e022c4cece1a4` (2026-11-16) | MIT (`engine/brender/LICENSE`) |
| `engine/inih/` | dethrace `lib/inih` (benhoyt/inih) | as dethrace above | BSD 3-clause (`engine/inih/LICENSE.TXT`) |

Left out of the copy:
- dethrace: `src/DETHRACE/pc-dos` (but `scancodes.h`, which `pc-all/allsys.c` includes), `src/DETHRACE/pc-win95` (the original DOS/Win95 system
  code), `src/harness/platforms` (SDL 1/2/3), `src/harness/os/{linux,macos,windows}.c`,
  `src/harness/audio/miniaudio.c`, `src/smackw32/*.c` (Smacker video), `lib/miniaudio`,
  `lib/stb`, `lib/libsmacker`, CMake files, docs, packaging, reccmp.
- BRender: `drivers/` other than `softrend`, `pentprim`, `virtual_fb` (no 3dfx, OpenGL,
  DirectDraw, VESA...), `examples/`, `tools/`, the x86 assembly (`*.asm`, `*.inc`), makefiles,
  CMake files, project files, and five `.c` files no build compiled (`core/fw/foo.c`,
  `core/host/ports.c`, `core/v1db/{horizon,ot_trav,query}.c`).

The BRender fork's software renderer (`drivers/pentprim`) is the original x86 assembly
transliterated line by line into C over emulated registers (`x86emu/`): correct, portable,
not fast. Kept as the reference renderer.
