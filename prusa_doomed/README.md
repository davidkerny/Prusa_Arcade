# prusa_doomed: DOOM for Prusa printers

> *One man. One spool. One shot at immortality.*
>
> Rumour has it that beyond the last door of a demon-infested military base waits a spool
> of Prusament so pure that whoever holds it can never die. Josef "Pepa" Prusa sets out on
> a trail of carnage to claim it, armed with a pistol, a knob and an unshakeable faith in
> open hardware. Between him and the spool: zombies, imps, toxic slime and doors that
> should have stayed shut. Will he succeed? And what will immortality cost him?
>
> **Help Pepa get his spool of Prusament.**

*A fan homage: the story is made up, and neither Josef Prusa nor Prusa Research has
anything to do with it.*

Part of [prusa_arcade](../README.md), games for Prusa printers.

A standalone firmware that you flash **instead of** the official firmware, the same way
as a Prusa firmware update. To go back, flash the official `.bbf`: the printer's
settings are still there, because this firmware never touches them
(**[SAFETY.md](SAFETY.md)** shows where in the code, claim by claim).

An unofficial community project, not affiliated with Prusa Research or id Software.

Česky: [README.cs.md](README.cs.md).

> **Status:** an earlier build ran on a real printer. The parts added since (fan control,
> weapon sounds, one shot per click, the new menus, the second map, the status bar face,
> the LEDs, the XL image, the easter egg) are tested on a PC only (`make unit-test`,
> `make host-test`, `make audio-preview`). Version 0.5.0, changes in
> [CHANGELOG.md](CHANGELOG.md).

## Printers

| Printer | Board | File |
|---|---|---|
| MK4, MK4S, MK3.9, MK3.9S | xBuddy | `prusa_doomed-mk4-<version>.bbf` |
| MK3.5, MK3.5S | xBuddy | `prusa_doomed-mk3.5-<version>.bbf` |
| CORE One | xBuddy | `prusa_doomed-coreone-<version>.bbf` |
| CORE One L | xBuddy | `prusa_doomed-coreonel-<version>.bbf` |
| XL, any number of toolheads | XLBuddy | `prusa_doomed-xl-<version>.bbf`, not tested on an XL yet ([XL](#xl)) |

Both boards have the same MCU (STM32F427ZI), bootloader and display unit (ILI9488
480x320, knob, GT911 touch, three RGB LEDs). The xBuddy printers share one binary; only
the `.bbf` header (printer type, checked by the bootloader) differs. The XL has its own
binary: the same engine, with the board layer built for the XLBuddy (`XB_XL=1`). MINI
(Buddy board) is not supported.

The version is 0.5.0 at the moment (file `VERSION`). You also see it in the top right
corner of the main menu and at the bottom of READ THIS!. What changed in each version:
[CHANGELOG.md](CHANGELOG.md).

## What it never does

- never uses I2C2 (settings EEPROM) or SPI5 (external flash),
- never erases or writes the internal flash, never programs OTP,
- never writes the touch controller's configuration,
- never touches backup SRAM, keeps no saved games or settings,
- heaters off and stepper drivers disabled for the whole session (the XL's heaters are on
  its toolheads and bed, which Doom never talks to: [XL](#xl)).

Details, code locations and commands to check each point: [SAFETY.md](SAFETY.md).

## Controls

Right hand on the knob, left hand on the screen. The same list is in the game:
**main menu > READ THIS!**

| Action | Control |
|---|---|
| turn left / right | turn the knob (spinning fast turns up to 3x more) |
| fire | click: one click = one shot, holding never autofires |
| open a door, press a switch | click with a closed door or a switch right ahead ("smart click") |
| restart after dying | click |
| walk forward / back | left half of the screen: hold the top / bottom half |
| next weapon | tap the right half of the screen |
| menu | hold the knob 1 s (on the title screen a click is enough) |
| in menus | turn = choose, click = select, hold 1 s = back |
| quit to the bootloader | main menu > QUIT GAME, or hold the knob 10 s; click = yes, hold = no |

```
+---------------------+---------------------+
|                     |                     |
|   hold = FORWARD    |                     |
|                     |   tap =             |
+---------------------+   next WEAPON       |
|                     |                     |
|   hold = BACK       |                     |
|                     |                     |
+---------------------+---------------------+
```

- A click acts when the knob comes back up, so the 1 s hold for the menu never fires.
- **Smart click:** a closed (or closing) door or a switch within 64 units ahead (Doom's
  "use" range) is used instead of firing. A monster in the line of fire within 128 units
  wins: the click fires. Barrels don't count, so a click at a door doesn't shoot the
  barrel next to it.
- **No touch screen** (no GT911 found): a double click toggles walking forward.
- "Always run" is on (Options can turn it off).
- If turning feels reversed, build with `make CFLAGS_EXTRA=-DENCODER_INVERT=1`.

## Sound

The display's speaker (PA0 = TIM2_CH1, the pin the official firmware beeps with; older XL
boards use PD5, see [XL](#xl)).

- **Music** from the game data, looping. One square wave on the highest sounding note at
  50 % duty: as loud as the official firmware's loudest beep. Everything plays 2 octaves
  higher, the speaker can't do bass. Volume: Options > Sound Volume > Music.
- **Weapon sounds:** Doom's own PC speaker effects (`DP*` lumps, one tone per 1/140 s).
  They interrupt the music briefly; the music keeps time underneath and comes back on beat.
  Only the player's weapons, not monsters or doors. Volume: Sound Volume > Sfx.
- Listen on a PC: `make IWAD=doom1.wad SONG=D_E1M1 audio-preview` writes
  `build/preview/D_E1M1.wav` and `D_E1M1-pistol.wav` (the same `audio.c`, built with `gcc`).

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

## Easter egg

Finish the episode and, instead of the "order DOOM" page, the first map starts again as a
new game. A Prusament spool waits a few steps ahead: Prusa orange filament, the spool's
hexagonal flanges, turning. Walk into it:

| You get | Like the cheat |
|---|---|
| god mode (gold glasses on the status bar face) | IDDQD |
| every weapon in the data, the best one in hand, with full ammo | IDKFA |
| a backpack, armour 200 %, all six keys | IDKFA |

- With the default maps that is the shotgun, the chaingun, the rocket launcher and the
  chainsaw. The plasma gun and the BFG are not in the shareware data, so no cells either.
- The cheats can't be typed on the printer, so this is the only way to get them.
- The spool stands straight ahead if there is room, else 45° or 90° to a side or behind
  you: never in a wall, on a step or across a ledge.
- Until the printer is switched off (or QUIT GAME), every new game on the first map gets
  a spool. The unlock is kept in RAM only, nothing is saved.
- `tools/prusament.py` draws the spool (8 frames, a small ray tracer) and adds it to the
  data as a new sprite, `PSPL`. Picture of the frames: `make IWAD=doom1.wad spool-preview`
  writes `build/spool-preview.png`.
- A fan homage too: not made or endorsed by Prusa Research.

## Memory: why only two maps

| | available | used |
|---|---|---|
| Flash for the application | 1919 KB | engine 238 KB, game data 1612 KB (E1M1 + E1M9 + the spool), 69 KB free |
| RAM | 192 KB + 64 KB CCM | frame buffer 38 KB (CCM), static data 34 KB, Doom's heap 158 KB |

The external flash holds the official firmware's data, so it can't be used. `tools/strip_wad.py`
keeps only the chosen maps and what they need: their textures and music, the sprites of
the monsters and weapons in them. Data size after conversion (shareware `doom1.wad`, with
the spool), next to the 238 KB engine:

| Maps | Data | Fits? |
|---|---|---|
| E1M1 alone | 1237 KB | yes, 444 KB free |
| **E1M1 + E1M9** (default) | 1612 KB | yes, 69 KB free |
| E1M1 + one of E1M2 ... E1M8 | 1746 to 1937 KB | no, 65 to 255 KB too big |
| E1M1 + E1M2 + E1M3 | 2317 KB | no, 636 KB too big |
| all of episode 1 (9 maps) | 3346 KB | no, nearly twice the space |

E1M9 ("Military Base", the episode's secret map) costs the least to add. The maps in the
data are played in the vanilla order, with the secret map where E1M3's secret exit leads
(after E1M3): by default E1M1, then E1M9, then the end of the episode: the finale text,
then the [easter egg](#easter-egg). With one episode in the data, New Game skips the
episode menu.

Episodes 2 and 3 ("The Shores of Hell", "Inferno") are only in the full version's
`doom.wad`, not in the shareware `doom1.wad`. With a full `doom.wad` you can try their maps
instead, e.g. `MAPS=E2M1` (not tested yet; the build refuses an image that doesn't fit).

In the PC test (heap capped a little below the board's), E1M1 and E1M9 leave at least
87 KB of the heap free.

## Building

Needs `arm-none-eabi-gcc` and `arm-none-eabi-g++` (tested with 13.2, Ubuntu 24.04 packages
`gcc-arm-none-eabi` and `libnewlib-arm-none-eabi`) and `python3`; for the PC test also
`gcc-multilib`. The game data is not in this repository: bring your own `doom1.wad`.

```bash
make IWAD=doom1.wad bbf
```

| Step | Tool | What it does |
|---|---|---|
| shrink | `tools/strip_wad.py` | keeps the maps in `MAPS` (default `E1M1,E1M9`), their music, the sprites of the monsters and weapons in them and the PC speaker weapon sounds; drops the other sounds, the demos and names of missing maps, the player sprite (but the dead marines), the Load/Save and episode menu graphics, `HELP1` and the end pictures the easter egg replaces (`HELP2`, `CREDIT`) |
| face | `tools/prusa_face.py` | recolours the 42 status bar faces (cap, glasses, beard); skipped with `FACE=doomguy` |
| spool | `tools/prusament.py` | draws the easter egg's Prusament spool and adds it as the sprite `PSPL` |
| convert | `tools/gba_wad.py` | GBADoom's GbaWadUtil in Python: maps, textures, palette, pictures and music in the format the engine reads straight from flash |
| attach | `tools/attach_wad.py` | appends the data to each engine (xBuddy, XL); refuses an image over 1919 KB |
| pack | `tools/pack_bbf.py` | one `.bbf` per printer type, named and marked with the version from `VERSION` |

Result: `build/prusa_doomed-mk4-0.5.0.bbf`, `prusa_doomed-mk3.5-0.5.0.bbf`,
`prusa_doomed-coreone-0.5.0.bbf`, `prusa_doomed-coreonel-0.5.0.bbf`, `prusa_doomed-xl-0.5.0.bbf`
(older `.bbf` files in `build/` are deleted first). For a new version, change `VERSION` and
add it to `CHANGELOG.md`.
Other maps: `make IWAD=doom1.wad MAPS=E1M8 bbf` (comma separated).

Tests (all on a PC):

```bash
make unit-test
```

```bash
make IWAD=doom1.wad host-test
```

```bash
make IWAD=doom1.wad audio-preview
```

> A `.bbf` contains modified shareware Doom data, which may only be redistributed
> unmodified. Don't publish built `.bbf` files. Freedoom (`freedoom1.wad`, BSD licence)
> could be redistributed, but hasn't been tried with this pipeline yet.

## Flashing

1. **The "appendix" on the xBuddy (XL: XLBuddy) board must be broken off**, or the bootloader refuses
   unsigned firmware. **This voids the warranty and can't be undone.**
2. Note your current firmware version and download its **official `.bbf`**
   (help.prusa3d.com), so the way back is ready. Copy `prusa_doomed-<printer>-<version>.bbf` to a
   USB stick.
   Let the hotend cool below 50 °C first.
3. Select `prusa_doomed-….bbf` in the printer's file list and confirm. Doom's version is below 1.0
   on purpose, so the bootloader may ask about installing an older version: confirm.
4. The game starts at the title screen.

## Going back to the official firmware

- Put **only the official `.bbf`** on the USB stick.
- **Main menu > QUIT GAME**, click to confirm (or hold the knob 10 s, then click). The
  printer reboots into the bootloader's update mode and flashes the official `.bbf`. The
  official firmware always has a higher version, so it's a normal update.
- Blind, if the screen shows nothing: power on, wait 30 s, hold the knob 10 s, release, click.
- The red error screen offers the same (press the knob).
- Otherwise the standard Prusa procedure for flashing from USB through the bootloader.

Settings, calibration, Wi-Fi and Prusa Connect stay where they are: they live in the EEPROM,
which this firmware never touches.

## Reporting problems

A crash shows a red screen with the version, the error and the last log lines (among
them e.g. `prusa_doomed 0.5.0, xBuddy, BOM 37, touch: GT911, fans: normal signals` and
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
                   the easter egg (p_prusament.c)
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
Every change is inside `#if … XBUDDY` or marked with an `XBUDDY:` or `prusa_doomed:`
comment, so a `diff -r` against that commit shows all of them: 25 changed files (637 lines
added, 18 replaced, most of it in `m_menu.c`, `g_game.c` and `p_map.c`) and three new ones
(`include/i_xbuddy.h`, `include/p_prusament.h`, `source/p_prusament.c`, 222 lines). The
spool's entries in the `info.h` tables are not inside `#ifdef`: `tools/gbawad` builds the
game data's tables from the same header.
Not copied: the GBA and Windows platform files (`i_system_gba.cpp`, `i_system_e32.cpp`,
`i_audio.c`, `i_audio_win.c`), the sound mixer (`s_mix.c`, `s_mix_ref.c`, `s_mix_gba.s`,
`libtimidity/` and their headers), the GBA division code (`m_recip.c`, `fixeddiv.s`) and
`iwad/`.

What the changes do:

- knob and touch enter `G_BuildTiccmd` (`g_game.c`): one click = one shot (held until the
  weapon has fired, counted in `P_FireWeapon`), smart click in `P_XBuddyClickUses` (`p_map.c`,
  the "use" trace without triggering anything);
- `S_StartSoundAtVolume` (`s_sound.c`) passes only the player's weapon sounds to the
  speaker, no mixer;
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
- the easter egg (`p_prusament.c`): `F_Ticker` (`f_finale.c`) starts the first map again
  instead of showing the end picture, `G_DoLoadLevel` (`g_game.c`) places the spool, a new
  thing type `MT_PRUSAMENT` with the sprite `PSPL` (`info.h`, `info.c`), and picking it up
  (`p_inter.c`) gives what IDDQD and IDKFA give.

## Licence

- Engine: GBADoom / PrBoom, GNU GPL v2 or later (see the file headers).
- Everything else in `platform/` and `tools/`: GNU GPL v3 or later ([LICENSE](LICENSE)),
  because hardware details (pins, display init, `.bbf` format) come from
  [Prusa-Firmware-Buddy](https://github.com/prusa3d/Prusa-Firmware-Buddy) (GPL v3). The
  firmware as a whole is distributed under GPL v3.
- CMSIS headers: Apache 2.0 ([third_party/cmsis](third_party/cmsis/README.md)).
- No game data, except what GBADoom itself ships: the status bar picture
  (`engine/source/gfx/stbar.h`) and its extra lumps (`tools/gbawad/gbadoom.wad`: status bar
  digits, two menu titles, a credits text), both unchanged.
