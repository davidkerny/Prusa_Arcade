# DOOM for Prusa printers with the xBuddy board

A standalone firmware that you flash **instead of** the official firmware, the same way
as a Prusa firmware update. To go back, flash the official `.bbf`: the printer's
settings are still there, because this firmware never touches them
(**[SAFETY.md](SAFETY.md)** shows where in the code, claim by claim).

An unofficial community project, not affiliated with Prusa Research or id Software.

Česky: [README.cs.md](README.cs.md).

> **Status:** an earlier build ran on a real printer. The parts added since (fan control,
> weapon sounds, one shot per click, the new menus) are tested on a PC only
> (`make unit-test`, `make host-test`, `make audio-preview`).

## Printers

All have the xBuddy board (STM32F427ZI, ILI9488 480x320 display, knob, GT911 touch).

| Printer | File |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `doom-mk4.bbf` |
| MK3.5, MK3.5S | `doom-mk3.5.bbf` |
| CORE One | `doom-coreone.bbf` |
| CORE One L | `doom-coreonel.bbf` |

The binary is the same for all; only the `.bbf` header (printer type, checked by the
bootloader) differs. XL (XLBuddy) and MINI (Buddy) are not supported.

## What it never does

- never uses I2C2 (settings EEPROM) or SPI5 (external flash),
- never erases or writes the internal flash, never programs OTP,
- never writes the touch controller's configuration,
- never touches backup SRAM, keeps no saved games or settings,
- heaters off and stepper drivers disabled for the whole session.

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

The display's speaker (PA0 = TIM2_CH1, the pin the official firmware beeps with).

- **Music** from the game data, looping. One square wave on the highest sounding note at
  50 % duty: as loud as the official firmware's loudest beep. Everything plays 2 octaves
  higher, the speaker can't do bass. Volume: Options > Sound Volume > Music.
- **Weapon sounds:** Doom's own PC speaker effects (`DP*` lumps, one tone per 1/140 s).
  They interrupt the music briefly; the music keeps time underneath and comes back on beat.
  Only the player's weapons, not monsters or doors. Volume: Sound Volume > Sfx.
- Listen on a PC: `make IWAD=doom1.wad SONG=D_E1M1 audio-preview` writes
  `build/preview/D_E1M1.wav` and `D_E1M1-pistol.wav` (the same `audio.c`, built with `gcc`).

## Fans

The hotend (heatbreak) fan turns slowly, the print fan is off: what an idle printer sounds
like. Software PWM as in the official firmware (1 kHz tick, 50 steps, 1.5 s at full speed
to start, then 40 %). xBuddy boards before BOM 37 invert the fan signals; the BOM id is read
from the MCU's OTP area (read only), the official firmware's rule. `fans.c`.

## Memory: why only one map

| | available | used |
|---|---|---|
| Flash for the application | 1919 KB | engine 236 KB, game data 1523 KB (E1M1), 160 KB free |
| RAM | 192 KB + 64 KB CCM | frame buffer 38 KB (CCM), static data 34 KB, Doom's heap 158 KB |

The external flash holds the official firmware's data, so it can't be used. `tools/strip_wad.py`
keeps only the chosen maps and what they need (textures, the sprites of the monsters in
them, their music). Data size after conversion, shareware `doom1.wad`, engine 236 KB:

| Maps | Data | Fits? |
|---|---|---|
| **E1M1** (default) | 1523 KB | yes, 160 KB free |
| E1M8 | 1592 KB | yes, 90 KB free |
| E1M9 | 1448 KB | yes, 235 KB free |
| E1M2 ... E1M7, each alone | 1726 to 1951 KB | no, 44 to 269 KB too big |
| E1M1 + E1M9 | 1800 KB | no, 117 KB too big |
| E1M1 + E1M2 | 2068 KB | no, 386 KB too big |

After the last map in the data the game ends like the end of an episode.
Episodes 2 and 3 ("The Shores of Hell", "Inferno") are only in the full version's
`doom.wad`, not in the shareware `doom1.wad`. With a full `doom.wad` you can try one of
their maps instead, e.g. `MAPS=E2M1` (not tested yet; the build refuses an image that
doesn't fit). With one episode in the data, New Game skips the episode menu.

In the PC test (heap capped a little below the board's), E1M1 leaves at least 99 KB of the
heap free.

## Building

Needs `arm-none-eabi-gcc` and `arm-none-eabi-g++` (tested with 13.2, Ubuntu 24.04 packages
`gcc-arm-none-eabi` and `libnewlib-arm-none-eabi`) and `python3`; for the PC test also
`gcc-multilib`. The game data is not in this repository: bring your own `doom1.wad`.

```bash
make IWAD=doom1.wad bbf
```

| Step | Tool | What it does |
|---|---|---|
| shrink | `tools/strip_wad.py` | keeps the maps in `MAPS` (default `E1M1`), their music, the sprites of the monsters in them and the PC speaker weapon sounds; drops the other sounds, the demos of missing maps, `CREDIT` |
| convert | `tools/gba_wad.py` | GBADoom's GbaWadUtil in Python: maps, textures, palette, pictures and music in the format the engine reads straight from flash |
| attach | `tools/attach_wad.py` | appends the data to the engine; refuses an image over 1919 KB |
| pack | `tools/pack_bbf.py` | one `.bbf` per printer type |

Result: `build/doom-mk4.bbf`, `doom-mk3.5.bbf`, `doom-coreone.bbf`, `doom-coreonel.bbf`.
Other maps: `make IWAD=doom1.wad MAPS=E1M9 bbf`. `STRIP_FLAGS=--drop-pics` also drops the
"order DOOM" page shown at the end (38 KB).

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

1. **The "appendix" on the xBuddy board must be broken off**, or the bootloader refuses
   unsigned firmware. **This voids the warranty and can't be undone.**
2. Note your current firmware version and download its **official `.bbf`**
   (help.prusa3d.com), so the way back is ready. Copy `doom-<printer>.bbf` to a USB stick.
   Let the hotend cool below 50 °C first.
3. Select `doom-….bbf` in the printer's file list and confirm. Doom is version 0.0.1 on
   purpose, so the bootloader may ask about installing an older version: confirm.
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

A crash shows a red screen with the error and the last log lines (among them
`touch: GT911, fans: BOM nn, normal` and `fps N`). A photo of it helps, plus:

- printer model,
- does the knob turn the right way, does touch work (top left = forward),
- music and weapon sounds audible, fans as described above,
- does a click at a door open it and fire elsewhere.

## Repository

```
engine/            GBADoom (a PrBoom port, GPL v2+) with the changes for the printer
platform/xbuddy/   startup, clocks, safe state, ILI9488 (SPI6 + DMA), GT911, knob, fans, sound
third_party/cmsis/ CMSIS headers for the STM32F427 (Arm, STMicroelectronics, Apache 2.0)
tools/             strip_wad.py, gba_wad.py (+ gbawad/: the engine's tables), attach_wad.py,
                   pack_bbf.py, host_test/ (engine on a PC), unit_test/ (knob and fans on a PC),
                   audio_preview/ (speaker output to WAV)
```

`engine/` is [doomhack/GBADoom](https://github.com/doomhack/GBADoom) at commit `7763f5f`.
Every changed line is inside `#ifdef XBUDDY` or marked `XBUDDY:`, so a `diff -r` against that
commit shows all of them: 17 changed files and the new `include/i_xbuddy.h`, about 610 lines
added and 17 changed, half of it in `m_menu.c` and `p_map.c`.
Not copied: the GBA and Windows platform files (`i_system_gba.cpp`, `i_system_e32.cpp`,
`i_audio.c`, `i_audio_win.c`), the sound mixer (`s_mix.c`, `s_mix_ref.c`, `s_mix_gba.s`,
`libtimidity/`), the GBA division code (`m_recip.c`, `fixeddiv.s`) and `iwad/`. The mixer's
headers (`s_mix.h`, `gusbank.h`, `include/libtimidity/`) are still there, unused.

What the changes do:

- knob and touch enter `G_BuildTiccmd` (`g_game.c`): one click = one shot (held until the
  weapon has fired, counted in `P_FireWeapon`), smart click in `P_XBuddyClickUses` (`p_map.c`,
  the "use" trace without triggering anything);
- `S_StartSoundAtVolume` (`s_sound.c`) passes only the player's weapon sounds to the
  speaker, no mixer;
- menus (`m_menu.c`): no logo over the title picture, READ THIS! (controls) and QUIT GAME,
  no episode menu with one episode, episodes start at their first map in the data;
- the game type is recognised from an incomplete set of maps, demos of missing maps are
  skipped, a missing full-screen picture is drawn black, the episode ends after the last
  map in the data;
- save functions do nothing; "always run" is on; the 1 MB reciprocal table is replaced by
  hardware division; one frame buffer, so no screen "melt".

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
