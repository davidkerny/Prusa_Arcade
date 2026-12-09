# Changelog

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
