# Changelog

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
