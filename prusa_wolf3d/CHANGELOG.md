# Changelog

The version is in the file `VERSION`, the `.bbf` names and header, and on the Controls page.
It stays below 1.0, so every official firmware counts as newer.

## 0.1.0

First version. Tested on the MK4, MK3.5 and CORE One (2026-12-08), later also on the XL (Dec 2026).

- Wolfenstein 3D (Wolf4SDL `dc8b250`) on the xBuddy (MK4, MK4S, MK3.9, MK3.5, CORE One,
  CORE One L) and the XLBuddy (XL), on prusa_doomed's board code.
- 3D view at 480 x 256 with the status bar, CRT proportions; 2D art scaled to 480 x 320.
- Game data from the user's files (`make DATA=...`): shareware WL1 (10 levels) fits in 55 %
  of the flash; full WL6 supported by the tools, not tested.
- Knob and touch controls as prusa_doomed, with a smart click for doors and secret walls;
  a Controls page in the main menu; Quit restarts into the bootloader.
- PC speaker effects and the music as a square wave on the speaker.
- Tests: `make unit-test`, `make DATA=... host-test` (every map of the episode).
