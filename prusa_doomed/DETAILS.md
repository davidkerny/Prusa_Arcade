# prusa_doomed: details

The short version: [README.md](README.md). Every safety claim with its code: [SAFETY.md](SAFETY.md).

## Sound

The display's speaker (PA0 = TIM2_CH1, the pin the official firmware beeps with; older XL
boards use PD5, see [XL](#xl)).

- **Music** from the game data, looping. One square wave at 50 % duty: as loud as the
  official firmware's loudest beep. Everything plays 2 octaves higher, the speaker can't do
  bass. A chord (several notes held) starts with its top note, the melody in most tracks,
  and after 60 ms becomes an arpeggio: its 3 highest notes in turn, 20 ms each, like the
  Wolfenstein 3D music. Volume: Options > Sound Volume > Music.
- **Weapon sounds** made on the fly like prusa_quake's (`sfx_synth.c`): a noisy crack for the
  pistol and the chaingun (57 ms, so a burst stays a burst), a bang for the shotgun, a rising
  whoosh for a rocket and a falling rumble for its explosion. The chainsaw keeps Doom's own
  PC speaker sounds (`DP*` lumps). All in Doom's PC speaker format, one tone per 1/140 s.
  They interrupt the music briefly; the music keeps time underneath and comes back on beat.
  Only the player's weapons and explosions within 1200 units, not monsters or doors.
  Volume: Sound Volume > Sfx.
- **A fanfare** at one moment of the story (no spoilers here), about 4 s long. The music
  waits for it, then goes on where it was; weapon sounds are skipped meanwhile. Volume: the
  louder of Music and Sfx.
- Listen on a PC: `make IWAD=doom1.wad SONG=D_E1M1 audio-preview` writes
  `build/preview/D_E1M1.wav`, `D_E1M1-weapons.wav` and `D_E1M1-fanfare.wav` (the same
  `audio.c`, built with `gcc`), and fails if the fanfare's tones are no longer the approved
  ones (`tools/audio_preview/fanfare.txt`).

## Fans

On the xBuddy printers it is as on an idle printer with the official firmware (the XL:
[XL](#xl)): the print fan is off, and the hotend (heatbreak) fan runs only while the
nozzle is hot, e.g. right after a print: from 45 °C (the official firmware never stops it
above that) until the nozzle has cooled below 40 °C. It starts with 1 s at full speed, then
runs at 50 % (software PWM, 20 Hz, like the official firmware). A cold printer is silent.
The nozzle thermistor (PC0, ADC) is only read, averaged over 16 samples; unplugged, it
reads cold.

xBuddy boards before BOM 37 invert the fan signals; the BOM id is read from the MCU's OTP
area (read only), the official firmware's rule. Were that guess wrong, both fans would run
at full speed when cold (loud, harmless, easy to notice), and the hotend fan would still
run while the nozzle is hot: 50 % on is 50 % on with either polarity. `fans.c`.

## XL

Not tested on an XL yet. The XLBuddy board has the xBuddy's MCU, bootloader, display,
knob, touch and LEDs, so the game, the controls and the LEDs are the same. What differs is
in `safe_state.c`, `audio.c` and `fans.c`, chosen by the board's BOM id (read from the OTP,
as the official firmware does):

| | XL |
|---|---|
| heaters, hotend and print fans | On the toolheads (Dwarf) and the modular bed, each with its own MCU behind RS485. Doom never talks to them. 30 s after the last message from the main board they restart with the heaters off and stay so until the official firmware is back, as during a firmware update. Each toolhead runs its heatbreak fan itself. |
| steppers | disabled, TMC chip selects inactive, STEP pins low |
| speaker | PA0 as on the xBuddy, from BOM 9 and on BOM 4. Older boards have it on PD5, which no timer can drive, so a timer interrupt toggles it; PA0 is the X motor's STEP there and stays low. |
| LEDs | the three under the display. From BOM 9 the side LED strip shares the display's wires through a switch, which Doom holds on the front LEDs (PE9 low), so the strip gets no data. |
| electronics fan (PD14) | off, its start level in the official firmware |
| left alone | RS485 to the toolheads and the bed, the I/O expanders (toolhead resets, fan power), USB, Wi-Fi |

## Status bar face

The face in the status bar is a homage to Josef Prusa: grey cap, glasses, trimmed beard
(a dark line along the jaw, mustache, small chin patch, bare cheeks).
`tools/prusa_face.py` changes only the colours of Doom's 42 face pictures, pixel by pixel
(sizes, offsets and transparency stay), so the style and every animation are Doom's own:

| Face | Glasses |
|---|---|
| looking around, turning towards an attacker | white, the pupils follow the look |
| health below 60 % (pain faces 2 to 4) | pink, bloodshot |
| big hit ("ouch") | wide open eyes |
| holding fire for a while (rampage) | angry eyes |
| god mode | gold |
| dead | closed eyes |

- Before/after picture of all faces: `make IWAD=doom1.wad face-preview` writes
  `build/face-preview.png`.
- `make IWAD=doom1.wad FACE=doomguy bbf` keeps the marine.
- Only the faces it was drawn for are changed: those of DOOM 1.9 (`doom1.wad`), checked by
  a SHA-256 of the 42 pictures. Other data (Freedoom, mods) keeps its faces, with a warning.
- A fan homage: not made or endorsed by Josef Prusa or Prusa Research.

## Status LEDs

The three RGB LEDs under the display:

| When | What |
|---|---|
| you are hit | all three red: brighter for a bigger hit (160 + 4 × Doom's damage counter, at most 255) |
| afterwards | full red for at least 0.5 s and as long as the screen is tinted red, then they fade out over 1.5 s; a new hit makes them bright again |
| a gun fires | the middle one yellow while the muzzle flash lights the scene (not for the fist and the chainsaw) |
| outside a level, after QUIT GAME | off |

The yellow is the official firmware's warning colour on these LEDs (255, 255, 0).

They are a chain of four WS2811-type drivers on the display's SPI, listening while the
display's chip select (PD11) is high; the official firmware's order is left, middle, right.
The fourth driver is the display backlight: every write sets it to 100 %, as the official
firmware does at start. A write takes 0.2 ms between two frames and happens only when a
colour changes. The drivers keep nothing at power off; the bootloader and the official
firmware set them again. `leds.c`. Not tested on a printer yet;
`make IWAD=doom1.wad CFLAGS_EXTRA=-DLEDS=0 bbf` builds without any LED write (the backlight
then stays as the bootloader set it).

## Hi-res build

`make HIRES=1` (`-DXB_HIRES`, into `build-hires/`) draws the 3D view at the display's 480 x 256
pixels instead of 120 double-width columns x 128 rows scaled up 2x. A 123 KB frame buffer
does not fit next to the game, so the view is drawn as 4 strips of 120 x 256, one after the
other, into the first 30 KB of the usual 240 x 160 frame buffer, and each strip goes to its
columns of the display before the next one is drawn (`R_RenderPlayerViewStrips` in
`r_hotpath.iwram.c`, `D_XBuddyStrip` in `d_main.c`, `I_XBuddyPushStrip` in `system_glue.c`).

- A strip is a whole pass of the renderer with the column arrays of a 120-column view (clips,
  visplanes, openings, drawsegs), offset by the strip's first column; a pixel a column, the
  same field of view and proportions. `tools/hires_tables.py` works out the 480 x 256
  projection tables (`tables_hires.h`); it first checks that it gives `tables.c`'s 120 x 128.
- Sprites: a pass over the whole view first collects them (it draws nothing, only the lines
  that hide them), then each strip draws its part, so a monster is not cut off at a strip edge.
- The messages and the menu are drawn into each strip, 2 x 2 display pixels a frame buffer
  pixel (`V_XBuddyOverlayPixel`), so they look as in the normal build. The automap and the
  screens outside a level are the normal 240 x 160 ones.
- After the strips only the status bar is sent, and only when it or the palette changed: the
  view is 70 ms of SPI (42 MHz), the whole screen 88 ms.
- Memory: 3.9 KB more RAM for the bigger tables (3.9 KB less zone heap, the PC test caps it
  so too), 4 KB less flash.
- Tested on the MK4: it plays well. The frame rate is not measured (logged as `fps N`
  every second, see the error screen). With `HIRES` unset every `XB_HIRES` part is left out.

## Memory: why only two maps

| | available | used |
|---|---|---|
| Flash for the application | 1919 KB | engine 238 KB, game data 1612 KB (E1M1 + E1M9), 68 KB free |
| RAM | 192 KB + 64 KB CCM | frame buffer 38 KB (CCM), static data 34 KB, Doom's heap 158 KB |

The external flash holds the official firmware's data, so it can't be used. `tools/strip_wad.py`
keeps only the chosen maps and what they need: their textures and music, the sprites of
the monsters and weapons in them. Data size after conversion (shareware `doom1.wad`), next
to the 238 KB engine:

| Maps | Data | Fits? |
|---|---|---|
| E1M1 alone | 1237 KB | yes, 444 KB free |
| **E1M1 + E1M9** (default) | 1612 KB | yes, 68 KB free |
| E1M1 + one of E1M2 ... E1M8 | 1746 to 1937 KB | no, 66 to 256 KB too big |
| E1M1 + E1M2 + E1M3 | 2317 KB | no, 637 KB too big |
| all of episode 1 (9 maps) | 3346 KB | no, nearly twice the space |

E1M9 ("Military Base", the episode's secret map) costs the least to add. The maps in the
data are played in the vanilla order, with the secret map where E1M3's secret exit leads
(after E1M3): by default E1M1, then E1M9, then the end of the episode. With one episode
in the data, New Game skips the episode menu.

Episodes 2 and 3 ("The Shores of Hell", "Inferno") are only in the full version's
`doom.wad`, not in the shareware `doom1.wad`. With a full `doom.wad` you can try their maps
instead, e.g. `MAPS=E2M1` (not tested yet; the build refuses an image that doesn't fit).

In the PC test (heap capped a little below the board's), E1M1 and E1M9 leave at least
87 KB of the heap free.

## Reporting problems

A crash shows a red screen with the version, the error and the last log lines (among
them e.g. `prusa_doomed 0.8.0, xBuddy, BOM 37, touch: GT911, fans: normal signals` and
`fps N`). A photo of it helps, plus:

- printer model and the version (main menu, top right),
- does the knob turn the right way, does touch work (top left = forward),
- music and weapon sounds audible, fans as described above,
- does a click at a door open it and fire elsewhere,
- do the LEDs under the display turn red when you're hit and fade out slowly, does the
  middle one flash yellow when you fire, does the backlight stay on,
- on an XL: the BOM from the log line, since the speaker and LED wiring depend on it.

## Repository

```
engine/            GBADoom (a PrBoom port, GPL v2+) with the changes for the printer and
                   the story (p_prusament.c, spoilers)
platform/xbuddy/   startup, clocks, safe state (xBuddy and XLBuddy), ILI9488 (SPI6 + DMA),
                   GT911, knob, fans, sound, status LEDs
third_party/cmsis/ CMSIS headers for the STM32F427 (Arm, STMicroelectronics, Apache 2.0)
VERSION            the version; CHANGELOG.md: what changed in each one
tools/             strip_wad.py, prusa_face.py, prusament.py, gba_wad.py (+ gbawad/: the
                   engine's tables), attach_wad.py, pack_bbf.py, host_test/ (engine on a
                   PC), unit_test/ (knob, fans, LEDs and safe state on a PC), audio_preview/
                   (speaker output to WAV)
```

`engine/` is [doomhack/GBADoom](https://github.com/doomhack/GBADoom) at commit `7763f5f`.
Every change is inside `#if … XBUDDY` or `#ifdef XB_HIRES` or marked with an `XBUDDY:` or
`prusa_doomed:` comment, so a `diff -r` against that commit shows all of them: 33 changed
files (1100 lines added, 24 replaced by 41, most of it in `r_hotpath.iwram.c`, `m_menu.c`,
`g_game.c` and `p_map.c`) and four new ones (`include/i_xbuddy.h`, `include/p_prusament.h`,
`source/p_prusament.c`, `source/tables_hires.h` from `tools/hires_tables.py`, 632 lines). The
new sprite's entries in the `info.h` tables are not inside `#ifdef`: `tools/gbawad` builds the
game data's tables from the same header.
Not copied: the GBA and Windows platform files (`i_system_gba.cpp`, `i_system_e32.cpp`,
`i_audio.c`, `i_audio_win.c`), the sound mixer (`s_mix.c`, `s_mix_ref.c`, `s_mix_gba.s`,
`libtimidity/` and their headers), the GBA division code (`m_recip.c`, `fixeddiv.s`), two unused headers
(`i_system_win.h`, `m_misc.h`) and `iwad/`.

What the changes do:

- knob and touch enter `G_BuildTiccmd` (`g_game.c`): one click = one shot (held until the
  weapon has fired, counted in `P_FireWeapon`), smart click in `P_XBuddyClickUses` (`p_map.c`,
  the "use" trace without triggering anything), the test cheat runs IDDQD's code (`m_cheat.c`);
- `S_StartSoundAtVolume` (`s_sound.c`) passes only the player's weapon sounds and
  explosions nearby to the speaker, no mixer;
- menus (`m_menu.c`): no logo over the title picture but the version in the corner, READ
  THIS! (controls) and QUIT GAME instead of Load/Save Game (no saved games), no episode menu
  with one episode;
- the game type is recognised from an incomplete set of maps, demos of missing maps are
  skipped, a missing full-screen picture is drawn black;
- the maps in the data are played in the vanilla order (`G_NextMapInWad`, `g_game.c`), the
  episode ends after the last one; the intermission shows only the names of maps in the
  data (`wi_stuff.c`);
- save functions do nothing; "always run" and high detail are on; the 1 MB reciprocal
  table is replaced by hardware division; one frame buffer, so no screen "melt";
- the ending: `p_prusament.c`, called from `f_finale.c`, `g_game.c` and `p_inter.c`, with
  a new thing type in `info.h` and `info.c`. No spoilers here: the code tells.

