# Changelog

You can see the version in four places:

- in the file names, e.g. `prusa_doomed-mk4-0.8.0.bbf` (up to 0.4.0 `doom-mk4-0.4.0.bbf`),
- in the top right corner of the main menu,
- at the bottom of READ THIS!,
- on the error screen.

It comes from the file `VERSION` and stays below 1.0, so the bootloader always sees the
official firmware as newer. Builds up to 0.3.0 show no number; their `.bbf` header says 0.0.1.
Git tags `v0.1.0` and later mark each version.

## 0.8.0 (2026-12-09)

- Music: a chord plays as an arpeggio (its top note first, then its notes in turn every
  20 ms), like the Wolfenstein 3D music; fast melodies stay as they were.
- Weapon sounds like prusa_quake's, made on the fly: short noisy shots (a chaingun burst is
  a burst now), a rocket whoosh and its explosion. The chainsaw sounds as before.
- The WAD keeps only the chainsaw's PC speaker sounds.

## 0.7.0 (2026-12-08)

- Hi-res build, `prusa_doomed-hires-<printer>-0.7.0.bbf` (version `0.7.0-hires` in the
  game): the 3D view at the display's full 480 x 256, like prusa_wolf3d. Tested on the MK4.
  How it works: DETAILS.md.
- The normal build is 0.6.2's code: built with 0.6.2's version and date, it gives 0.6.2's
  `.bbf` files byte for byte.
- Reproducible builds: the date compiled in is the last commit's, not the build's.

## 0.6.2 (2026-12-06)

- Sound Volume and Gamma: a click past the top of a slider goes back to 0, so the music
  and the sound effects can be switched off, and the gamma lowered again.
- Sound effects at 0 no longer silence the music for a moment.
- A new text at the end of the episode.

## 0.6.1 (2026-12-06)

- Brighter by default: Options > Gamma starts at 2 of 4 (was 0), so dark rooms are no
  longer black on the printer's display.
- README: short, with the steps on the printer and how to check that it is safe; the
  details moved to DETAILS.md. The Czech READMEs are gone: the documentation is English.
- Removed: two unused engine headers, and `fanfare.wav` from the audio preview.

## 0.6.0 (2026-12-06)

- A fanfare at one moment of the story (no spoilers here). The music waits for it, then
  goes on where it was. `make audio-preview` renders it over the music
  (`D_E1M1-fanfare.wav`) and fails if its tones are no longer the approved ones.
- A test cheat for god mode on the touch screen, described in the README.
  It is on purpose not on the controls page.
- No spoilers in the documentation any more: the ending is a surprise again.
- README: the count of changed engine lines was wrong; it is right now.
- 68 KB of flash stay free (0.5.0: 69 KB).

## 0.5.0 (2026-12-06)

- XL: a second image for the XLBuddy board, `prusa_doomed-xl-0.5.0.bbf`. The same game,
  knob, touch, music and LEDs. The safe state follows the board's revision (BOM). The
  heaters and fans are on the toolheads and the bed, and Doom leaves them alone. Not tested
  on an XL yet.
- A surprise at the end of the episode (no spoilers here).
- The "order DOOM" page is no longer in the data: the end of the episode doesn't show it
  any more. 69 KB of flash stay free (0.4.0: 49 KB).
- New name: prusa_doomed, part of the prusa_arcade repository. The files are now
  `prusa_doomed-<printer>-<version>.bbf`. The log on the error screen names the board, e.g.
  `prusa_doomed 0.5.0, xBuddy, BOM 37, touch: GT911, fans: normal signals`.
- The README tells the story: Josef "Pepa" Prusa's quest for a spool of Prusament that
  grants immortality.
- Cleanup: the unused sound mixer headers are gone, and the build has no compiler warnings.

## 0.4.0 (2026-12-06)

- Face: a trimmed beard as in the mock-up (dark line along the jaw, mustache, small chin
  patch, bare cheeks). The closed mouth is a dark skin line instead of an orange one.
- LEDs: after a hit, all three stay red for at least 0.5 s, and for as long as the screen
  is tinted red. Then they fade out over 1.5 s; a new hit makes them bright again.
- LEDs: the middle one lights yellow while a gun fires (its muzzle flash; not the fist or
  the chainsaw).
- Version numbers: this file, `VERSION`, and the `.bbf` names and header.

## 0.3.0 (2026-12-05)

- Status bar face in the style of Josef Prusa:
  - grey cap, glasses with white lenses and pupils, beard,
  - pink glasses from pain level 2, gold in god mode,
  - `FACE=doomguy` keeps the marine.
- The LEDs under the display flash red when you are hit.
- `CFLAGS_EXTRA=-DLEDS=0` builds without any LED write.

## 0.2.0 (2026-12-05)

- Two maps: E1M1 and E1M9 (Military Base), then the end of the episode.
- Quiet idle fans:
  - print fan off,
  - hotend fan only while the nozzle is hot (from 45 °C until below 40 °C).
- High detail by default.

## 0.1.0 (2026-12-05)

- First version in git: GBADoom as a standalone firmware for the xBuddy board, with E1M1.
- Controls: knob and touch.
- Sound: music and weapon sounds on the display speaker.
- Safety: the EEPROM, the external flash, the bootloader and OTP stay untouched.
- Tools: build tools and the PC tests.
