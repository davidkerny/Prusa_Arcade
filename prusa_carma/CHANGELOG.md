# Changelog

## 0.0.1 (Dec 2026): PC test, ARM size probe, static RAM 296 -> 198 KB

- Imported Dethrace `776c14c` and the BRender 1.3.2 fork `d874c6f` (subset, unmodified first
  commit; `engine/UPSTREAM.md`).
- Own Makefile. `make host`: the game on a PC without a window (32-bit, ASan/UBSan), virtual
  time, scripted keys, PPM shots, heap accounting per memory class; no network, no Smacker.
- `make arm-probe`: the engine for Cortex-M4F with board stubs, size report.
- Engine edits (`#ifdef PRUSA_CARMA`):
  - allocators (`drmem.c`, BRender `stdmem.c`, replay buffer, TRNSLATE buffer) through
    `carma_alloc()`; our headless platform registered in `harness.c`;
  - BRender pentprim: primitive tables `const`; `renderBegin` hands out one RAM copy of the
    matched block (upstream wrote the subdivide flag into the table) (-41 KB);
  - Dethrace font width tables as bytes, with a range check while loading (-14 KB);
  - harness config: small fixed buffers, one game directory (-12.6 KB);
  - BRender predefined tokens `const`, walked after the run-time tokens in upstream's order
    (-13 KB; `make unit-test` compares the token dump with upstream's `token.c`);
  - `gEdit_funcs` (edit-mode key table) `const` (-5.6 KB);
  - BRender datafile stack 1024 -> 64 entries, peak counted (-11.5 KB).
- `make unit-test`: script parser, token table.
