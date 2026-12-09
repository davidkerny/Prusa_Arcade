# Changelog

## 0.2.0 (alpha)

- Printer test: `prusa_quake-mk4-0.2.0-xflash.bbf` runs on an MK4 (Michal). Other printers
  and the non-xflash builds of 0.2.0 not tested on hardware.
- `-xflash` builds (mk4, mk3.5, coreone, coreonel; not xl): level data that does not fit
  the internal flash cache goes into `/quake/cache.bin` in the official firmware's littlefs
  on the external W25Q64 (XFLASH.md option (a), approved by Kerny). littlefs 2.8.0 copied
  unmodified from the official 8.0.3 tree, official config, never formats; one SPI5 writer
  limited to 0x043000-0x7FFFFF, 4 KB erase + page program only; free-space rule; file
  reused for the same level; power-cut safe (trailer last); delete on quit (default) or
  knob at boot; lfs error -> off + `/resources_revision` removed (official firmware
  reinstalls `/res` from its bbf). PC test: zero stick reads on all 9 shareware maps.
- `-xflash` data `PAK0XF.PAK`: full monster animation, model skins at 1/2 again.
- `-xflash`: internal flash cache from sector 11 (the image needs sector 10).
- ST-Link backup/restore of the whole xFLASH: `tools/xflash_swd.py` + SWD mode in the game.
- Tests: `make xflash-test` (emulated chip + official-like littlefs: `mkxflash`),
  `xflash_test` unit test; flash cache unit test covers the sector-11 start.

## 0.1.2 (unreleased test build)

- Flash cache can no longer get stuck: 0.1.1 reused the common part from an earlier start
  and stopped with "engine flash: write over old data" on every start after a hub re-plug.
  Now the cache is erased and rebuilt at every start, the header (commit marker) is written
  last, every write and erase is verified; any inconsistency restarts the game once with the
  whole cache erased ("Flash cache rebuilt: restarting"), a second one shows the error
  screen. Holding the knob at the "flash cache" line erases the whole cache. PC test
  `make cache-test`: power cuts at random points, garbage, a write that does not stick.
- USB stick pulled while playing or loading: "USB stick removed - plug it back", the game
  continues when the same pak is back (size and first 16 bytes checked). Hub support was
  already on (4 devices).
- Speed: status bar pictures in flash (common zone grown to 128 KB, sectors 12-16; level
  zone 1152 KB), console background flat (not read from the stick), model frames halved
  (`pakprep.py` frame step, `pakconv` stores repeated frames once), monster/item skins at
  1/4 resolution, weapon view models first into flash. Stick reads while playing on the
  PC test: -87 % to -100 % per map (DETAILS).
- XFLASH.md: Kerny's research for moving the cache to xFLASH later (not implemented).

## 0.1.1 (unreleased test build)

- Fix the boot loop after "engine init" (0.1.0 on an MK4): newlib-nano's `rand()` allocates
  its state with `malloc()` on first use; there is no heap, so it asserted, `abort()` ->
  `_exit()` -> reboot into the bootloader with the update flag set; the bootloader found no
  new firmware and started the game again. Now: own `rand()`; `_exit()`, `abort()` and
  `assert()` show the error screen instead of rebooting.
- Map loading: MG24Quake's 16 KB sub-model buffer moved from the stack into the texture
  buffer (MINI404 run of 0.1.1 overflowed the 24 KB stack into the zone during a map load).
- Stack overflow guard (MPU, 32 bytes) and fault handlers on a fresh stack: a crash always
  shows the error screen with CFSR/HFSR/addresses.
- Boot diagnostics: reset cause of the previous reset (RCC CSR), "previous boot ended at"
  from a breadcrumb that survives the reset, one status line per engine init step, flash
  erase/copy progress.
- Flash erase runs entirely from RAM (start bit included) and kicks the watchdog while
  waiting; data cache reset after programming.
- Status text drawn through a 96-byte buffer (was in the texture buffer).

## 0.1.0 (unreleased test build)

- MG24Quake engine on the xBuddy/XLBuddy: data from a USB stick, per-level copy into an
  internal-flash cache (sectors 10-23) through a single checked driver; what does not fit
  is read from the stick when drawn.
- PC tools instead of Windows ones: `tools/pakprep.py`, `tools/pakconv` (C).
- Beeper sounds, flat sky, mip 0 and half the skin resolution dropped.
- Touch joystick + buttons on the left, knob turn/fire on the right.
- Boot status lines and a `qdbg` block for SWD.
- `-cacheoff` variant: hardware test, no flash writes.
- Engine fixes: `sv_main.c` clear count (bytes vs words), `d_surf.c` light style 255,
  `r_bsp.c` surface marks used after return, no build date (reproducible builds).
