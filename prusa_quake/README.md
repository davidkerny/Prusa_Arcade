# prusa_quake

Quake (shareware episode 1) as a standalone firmware for Prusa printers with an xBuddy board
(MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L) or an XLBuddy board (XL). Alpha, version
0.2.0. 0.1.1 runs on an MK4 (demos, slowly). 0.2.0 adds `-xflash` builds (xBuddy only):
whole levels cached in a file of the printer's own file system on its external flash (zero
stick reads on the PC test, full animation); 0.2.0 `-xflash` runs on an MK4 (Michal's test).

Engine: [MG24Quake](https://github.com/next-hack/MG24Quake) by Nicola Wrachien (next-hack),
Quake for 276 KB of RAM, from id Software's Quake source. Board code from prusa_wolf3d /
prusa_doomed, USB host from ZX_Spectrum_Emulator.

**Read SAFETY.md first.** This firmware uses internal flash sectors 10-23 (`-xflash`: 11-23) as
a cache for the game data (the other games never write flash). The `-cacheoff` builds do not.
The `-xflash` builds also write one file, `/quake/cache.bin`, into the official firmware's
littlefs on the external flash (XFLASH.md); back it up first (HANDOFF.md, ST-Link).
If that littlefs got damaged, the official firmware reformats it and restores only its GUI
resources from the .bbf: phase-stepping calibration, a custom Connect CA certificate and the
E2EE key (if any) would be lost (SAFETY.md, "What the official firmware can restore").

## What you need

- A printer whose bootloader accepts unsigned firmware (appendix broken off).
- A USB stick (FAT32 or exFAT) with the game data: `QUAKE/PAK0SLIM.PAK` (and
  `QUAKE/PAK0XF.PAK` for the `-xflash` builds), made from the shareware `pak0.pak` (below).
  The stick stays in the printer while playing.

## Files

| File | What |
|---|---|
| `prusa_quake-<printer>-0.2.0-cacheoff.bbf` | hardware test only, no flash writes: display, knob, touch, beeper, USB stick speed. Flash this first. |
| `prusa_quake-<printer>-0.2.0.bbf` | the game, internal flash cache only |
| `prusa_quake-<printer>-0.2.0-xflash.bbf` | the game with the xFLASH level cache (not `xl`) |
| `PAK0SLIM.PAK` | game data for the first two, to `QUAKE/PAK0SLIM.PAK` on the stick |
| `PAK0XF.PAK` | game data for `-xflash` (full animation, skins 1/2), to `QUAKE/PAK0XF.PAK` |

`<printer>`: `mk4` (MK4/MK4S/MK3.9), `mk3.5`, `coreone`, `coreonel`, `xl`.

## Building

```bash
# Quake 1.06 shareware: quake106.zip (sha256 ec6c9d34b1ae0252ac0066045b6611a7919c2a0d78a3a66d9387a8f597553239)
# contains id1/pak0.pak (sha256 35a9c55e5e5a284a159ad2a62e0e8def23d829561fe2f54eb402dbc0a9a946af)
make DATA=path/to/id1 data   # -> build/PAK0SLIM.PAK, build/PAK0XF.PAK (sizes, sha256: out/quake/SHA256SUMS)
make bbf                     # -> build/prusa_quake-<printer>-0.2.0.bbf
make bbf CACHE=off           # -> build/prusa_quake-<printer>-0.2.0-cacheoff.bbf
make bbf XFLASH=on           # -> build/prusa_quake-<printer>-0.2.0-xflash.bbf (not xl)
make unit-test               # flash driver range checks, fans, LEDs, safe state
make LIB32=<lib32 root> DATA=path/to/id1 host-test   # the engine on a PC, see HANDOFF.md
```

Needs arm-none-eabi-gcc (16.2.0 used), Python 3, a host gcc with 32-bit support.

## Playing

Every start erases the cache (sectors that are not blank, a few seconds; the first time up to
~25 s); every level start erases and fills the level part again (~10-20 s). Status lines show
each step. Hold the knob while the "flash cache" line shows: the whole cache is erased.
Pulling the stick pauses the game until it is back.

`-xflash`: the first time a level is played its data is written to `/quake/cache.bin` on the
external flash (~10 s); the same level again (after dying) reuses it. Hold the knob at the
"flash cache" line: also deletes `/quake`. Quitting (hold the knob 10 s) asks: delete the
xFLASH cache (default, clean exit) or keep it.

- Left thumb: joystick (move, strafe), JUMP, WEAPON (next), MENU.
- Knob: turn = turn, press = fire, hold 1 s = menu, hold 10 s = back to the bootloader.
- Menus: knob turn = up/down, press = select.

No saved games and no saved settings in 0.2.0. No sound except beeps.

## Licence

GPL 3 (LICENSE). MG24Quake and the Quake engine source: GPL 2 or later. littlefs
(`third_party/littlefs`, `-xflash` builds): BSD-3-Clause, its LICENSE.md. Quake game data is
id Software's; only the shareware episode may be passed on, and not with this repository.
