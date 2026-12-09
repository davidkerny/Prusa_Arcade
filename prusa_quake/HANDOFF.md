# prusa_quake handoff

State 0.2.0: builds, PC tests pass (maps, demos, cache heal, xFLASH). Printer (MK4, Kerny):
0.1.1 game runs (demos) at 1.5 fps; 0.1.2 (self-healing cache, stick re-plug, fewer stick
reads) under test. 0.2.0 `-xflash` runs on an MK4 (Michal's test); details (fps, load
times, stick reads) not reported yet.
Memory and data numbers: DETAILS.md. Safety: SAFETY.md.

**xFLASH** (Kerny approved, xBuddy only): reference [XFLASH.md](XFLASH.md) option (a). Level
data that does not fit the internal flash cache goes into `/quake/cache.bin` in the official
littlefs; reads while playing go straight to the chip through a block map (PC: zero stick
reads on all 9 maps). Code: `port/xcache.c` (policy-free file cache, littlefs),
`port/lfs_glue.c` (littlefs 2.8.0 + block lookup), `port/xbuddy/xflash.c` (the only chip
writer), `port/data_port.c` `port_level_ready()` (what goes in), `port/pcache.c` (ranges
with `RX` flag = in the file).

## Build

```bash
make DATA=../../data/quake/id1 data      # build/PAK0SLIM.PAK (pakprep.py + pakconv)
make bbf-all                             # 5 printers x {game, -cacheoff} + 4 x -xflash
make unit-test
# PC test: 32-bit (the engine assumes 32-bit pointers), ASan/UBSan. Needs gcc multilib or
# the Arch packages lib32-glibc + lib32-gcc-libs extracted somewhere (bsdtar -xf), LIB32=that dir.
make LIB32=~/Projects/prusa_arcade_work/ref/lib32 DATA=../../data/quake/id1 host-test
make ... host-test SCRIPT=demos.txt      # timedemo demo1-3
make ... cache-test                      # power cuts / garbage / failed write -> next start heals
make ... xflash-test                     # xFLASH cache on an emulated chip (mkxflash image)
```

PC test: `build/host/run.log` (`mem` line per map: engine flash, copied bytes, models,
stick reads, zone free, renderer peaks), `build/host/shots`, `build/host/contact-sheet.png`.
`QHOST_REGION=0x08020000` (hex) emulates a bigger cache; `QHOST_TRACE=file` logs every stick
read (offset, length, playing). `QHOST_FLASH=file` keeps the cache between runs;
`QHOST_CUT=n`, `QHOST_DIRT=n`, `QHOST_STUCK=n`: see `tools/host_test/host_plat.c`. The `mem`
line's `fetches` = stick block reads while playing (~3 ms each on the printer). Timedemos
count no misses (no local server): use the map script for stick numbers.

## Layout

| Path | What |
|---|---|
| `engine/` | MG24Quake (`ref` commit in CHANGELOG of the import); runs its WIN32 (PC) paths on the printer too; changes marked `prusa_quake` |
| `port/` | `sys_port.c` (Sys_/VID_/IN_ glue), `snd_beep.c`, `pcache.c` (flash cache + stick reads), `data_port.c` (what goes to flash), `plat.h` (platform API) |
| `port/xbuddy/` | board (from prusa_wolf3d), `usb.c` (ZX 0.1.5), `xb_main.c` (main, display, controls, boot screen, qdbg, test screen), `flash_cache.c` + `flash_hal_stm32.c` (the only flash writer) |
| `tools/` | `pakprep.py`, `pakconv/`, `pack_bbf.py`, `host_test/`, `unit_test/`, `level_sizes.py` (old log format) |

## xFLASH cache (0.2.0, `-xflash`)

- Boot: `xcache_init`: chip IDs, mount (never format), fs geometry, `/resources_revision`,
  free-space rule (SAFETY X4); status line "xFLASH cache on: up to N KB ..." or "off: why".
- Level: internal flash as before (cache from sector 11: the image needs sector 10), then on
  the first frame `port_level_ready()` plans the rest (textures, lightmaps, model frames,
  models that did not fit, gfx.wad) as ranges of the file (max ~1 MB per level), and
  `xcache_commit` reuses the file if its trailer key/checksum match, else rewrites it
  (~0.4-0.8 MB per level: ~10 s at W25Q64 speeds, est.). The block map (u16 per 4 KB) goes
  into the internal flash level zone. Same level again (death) = reuse.
- Play: `xcache_read` = `xf_read` (SPI5 polled, 0x03 read) per range piece.
- Pak: `QUAKE/PAK0XF.PAK` (full animation, model skins 1/2). Mip 0 stays dropped: the
  surface cache (20 KB RAM) and d_minmip 1 are RAM limits, not data limits.
- Quit (knob 10 s): screen DELETE (default, 15 s) / keep. Knob held at boot: delete too.
- lfs error after writing: cache off, `/resources_revision` removed (SAFETY X5): the
  official firmware then needs its .bbf on the stick to reinstall `/res`.
- RAM: lfs state only while used, in `textureCacheBuffer` (scratch, 4 KB at +16 KB);
  `xcache` (100 B) and `xdump` (24 B) in CCM; ranges 176 (was 192) in `-xflash`.

### ST-Link: back up the whole xFLASH before the first `-xflash` test

pyOCD cannot read SPI flash itself; the `-xflash` firmware serves it over SWD
(`xb_main.c` `xdump_mode`, armed by the debugger through `xdump` in CCM .noinit).
```bash
uv venv && uv pip install pyocd
# printer runs prusa_quake-<model>-0.2.0-xflash.bbf of the same build as the .elf
.venv/bin/python tools/xflash_swd.py backup  build/quake-xbuddy-xflash.elf mk4-xflash.bin   # 8 MB, ~1-3 min
.venv/bin/python tools/xflash_swd.py verify  build/quake-xbuddy-xflash.elf mk4-xflash.bin   # after tests
.venv/bin/python tools/xflash_swd.py restore build/quake-xbuddy-xflash.elf mk4-xflash.bin   # 0x43000+ only
```
The script halts, writes the magic, resets (bootloader -> game -> "SWD xFLASH backup/restore
mode" status line), then reads 16 KB chunks via `textureCacheBuffer`. Restore writes only
differing 4 KB blocks of 0x043000-0x7FFFFF (blocks 0-66 are never written by the game, so
their backup is for reference). Power off to leave the mode. Keep the .bin: it holds the
printer's E2EE key. Not tested on hardware yet: first run `backup` twice and compare the
two files (`cmp`): equal = reading works.

## Flash cache (0.1.2)

Common zone sectors 12-16 (128 KB): engine boot data, pak directory, palette, gfx.wad
directory + status bar pictures (`pakprep.py` puts them first in gfx.wad). Level zone:
sectors 10, 11, 17-23 (1152 KB), per level: engine BSP data, lightmaps + textures, models
(weapons in the hand first), frames that do not fit stay on the stick. Everything is erased
and rebuilt at every start (nothing old is trusted); header = commit marker, written last.
Any write over old data, write or erase that does not stick -> `plat_cache_heal`: screen
"Flash cache rebuilt: restarting", restart into the game, whole cache erased; a second
failure in a row -> error screen. Knob held while the "flash cache" line shows: erase all.

## Boot diagnostics (0.1.1)

First status line: version, board, boot number, cause of the previous reset (IWDG, software,
power-on, pin, brown-out). Then, if the previous boot left a breadcrumb: "previous boot ended
at stage S, step 'X' N, T ms after start" and, after a crash, the fault registers (CFSR,
HFSR, MMFAR, BFAR, PC, LR). Stage numbers as `qdbg.stage` below. During engine init a grey
"step:" line names each Host_Init step; flash erase/copy show their progress.
Look up a PC: `arm-none-eabi-addr2line -f -e build/quake-xbuddy.elf 0x<PC>` (same commit).

## MINI404 (boot smoke test without a printer)

Not in git (sim-only changes): see PROGRESS_quake.md for the rig in
`~/.hermes/cache/scratch/simq` (`simpatch.py`: polled SPI instead of DMA, 512-byte USB
bulk packets, flash size/option byte checks skipped; `mkstick` makes a FAT32 image with
`QUAKE/PAK0SLIM.PAK`; `~/Projects/prusa_arcade_work/sim_zx/run.py` + `device_add
usb-storage,drive=usbstick`). Read `qdbg` / `crumb` (0x10000000) with `pmemsave`. The screen
does not render; it is very slow (a map load takes minutes).

## Printer test 0.2.0 `-xflash` (XFLASH.md 7; needs ST-Link backup first)

Preparation: official 8.0.3 MK4 bbf on the USB stick (next to `QUAKE/PAK0XF.PAK`).
1. Baseline on official 8.0.3: photos of Info -> Version, Settings -> Network (MAC/IP),
   Connect status, PrusaLink web UI in a browser (index + JS load), language Czech and
   back, one short print; note phase stepping state and E2EE key (Settings -> Network ->
   E2EE). ST-Link: `xflash_swd.py backup` (game bbf running), then back to official.
2. Optional: power-panic data: start a print, cut power mid-print, power on, "resume"
   prompt appears, finish/cancel.
3. Flash `prusa_quake-mk4-0.2.0-xflash.bbf`. Report the "xFLASH cache ..." boot line (KB,
   blocks used, /res). Play start, e1m1 (level load time with "writing level data", fps,
   stick reads should be 0), die once (reuse: load faster), pull power once while a level
   is being written, start again (must play). Quit -> keep; start; quit -> DELETE.
4. Flash official 8.0.3 bbf (same version as before: no "Looking for BBF"/copying screen
   expected; note if it appears).
5. Verify against step 1: GUI images/fonts, languages, PrusaLink web UI, Connect, WiFi/ESP,
   E2EE key present, phase stepping enabled/calibrated, settings, a short print.
6. Power panic: print, cut power, power on -> resume prompt, resume works.
7. Settings -> System -> "Save crash dump": no dump reported.
8. Flash a different official version (e.g. 8.0.2 via the bootloader), then 8.0.3 again,
   once with the cache file present (quit -> keep): both must install resources from USB.
9. Cleanup: game -> quit DELETE -> official FW; ST-Link `verify` against the backup (only
   `/quake`-related and lfs-metadata blocks may differ; `restore` if anything looks wrong).
   Optional final official Hard Reset with the bbf on USB.
Pass = every item identical to step 1. Report each step with photos; on any difference:
stop, `xflash_swd.py backup` again (second file) for analysis, then `restore`.

## Printer test, in this order

Report for each step: photo of the screen, and what the status lines say.

0. **0.1.2 game bbf**. Unsticks 0.1.1 (old cache is erased at start). Report: boot photo,
   time to first frame, fps line in the demo loop and in start/e1m1/e1m7 (e1m7, e1m8: no
   stick reads expected), "stick reads" number. Then: pull the stick while playing -> "USB
   stick removed - plug it back", re-plug (direct and via the hub) -> game continues. Hold
   the knob at the "flash cache" line -> "erasing the whole flash cache", game starts.
1. **`-cacheoff` bbf** (no flash writes). Boot: status lines "heaters off ...", "touch:
   GT911", "USB host on". Without stick: "No USB stick yet". With stick: "QUAKE/PAK0SLIM.PAK:
   11568972 bytes", then "USB: sequential N KB/s, random 1 KB read M ms" -> **report N and
   M** (decides how slow streamed data is). Test screen: knob count changes both ways,
   button beeps, touch coordinates follow the left thumb (x 0..159). Hold knob 3 s ->
   bootloader. Fans quiet, nothing heats.
2. **Game bbf**, first start: "flash cache: 1280 KB ..." then sector erase messages (up to
   ~25 s). If instead the test screen appears with a reason (e.g. "option bytes: ..."),
   report the reason: the cache refused itself, nothing was written.
3. Level load (start map): time from "loading level" to the first frame; any error screen
   text.
4. First frames: colours right (blue/brown, not swapped), 320x200 at the right of the
   screen, status bar visible. Bottom part of the 3D view sometimes missing for a frame is
   the known span overflow (DETAILS).
5. fps: shown under the game every 5 s ("N fps stick reads M"): report in the start room
   and in e1m1.
6. Controls: joystick direction/speed, JUMP, WEAPON, MENU, knob turn speed (6 degrees per
   detent), fire, menu navigation.
7. Beeps on shots, pickups, pain, doors.
8. Next maps (start -> e1m1 -> e1m2): load time, crashes ("stack overflow" fatal = RAM).
9. Quit with knob 10 s, flash the official firmware, confirm the printer is normal.

## SWD (optional, ST-Link)

`uv venv && uv pip install pyocd`; target `stm32f427xx` (or stm32f407 family). Attach without
reset (`pyocd commander -t stm32f427xx -O connect_mode=attach`). Address of the debug
block: `arm-none-eabi-nm build/quake-xbuddy.elf | grep qdbg` (address changes per build), then
`read32 0x200001c4 32`. Breadcrumb: `read32 <crumb> 16` (`nm`: 0x10000000; `-xflash`: 0x10000018) (magic 'QCB1', sum, boots, stage,
progress, ms, step string address, fault number, CFSR, HFSR, MMFAR, BFAR, PC, LR). Words: magic 'QDBG', stage (1 reset, 2 safe, 3 LCD, 4 USB, 5 stick,
6 pak, 7 cache, 8 engine, 9 level, 10 playing, 0xEE fatal), error, ms, frames, fps x10,
pak size, cache bytes, stick misses, stick reads, USB IRQs, flash erases, cache bytes free,
last frame ms, last present ms, stack bytes never used, 64 chars of the fatal message, then
(0.1.2) failed stick reads, stick pauses. Breadcrumb word 14 (0.1.2): 1 = this start is a
cache-heal retry.
Useful: stage + msg after a hang; fps/frame_ms/present_ms for speed; stack_free (< 1 KB =
danger); usb_reads growth per second.

## Known issues

- Game not yet seen running on hardware: flash erase stalls (interrupts off up to ~2 s per
  128 KB sector; the IWDG is kicked from RAM), display speed are guesses.
- Stack: 24 KB in CCM. MINI404 overflowed it during a map load before the sub-model buffer
  moved; now the MPU guard turns any overflow into a MemManage error screen (MMFAR in the
  guard, just below `_sstack`).
- 1152 KB level zone too small for start, e1m1-e1m6 (DETAILS: missing 49-233 KB): some
  lightmap/texture pieces and model frames read from the stick while playing (PC: 0.4-13
  block reads per frame, ~3 ms each). e1m7, e1m8: none. xFLASH is the planned fix.
- RAM: 256 KB vs MG24Quake's 276 KB. Cuts in DETAILS; 3.6 % of frames lose their bottom part
  (span overflow); stack ~24 KB with ~0.5 KB margin by estimate (`qdbg.stack_free`).
- Every level start erases and rewrites the level part of the cache (flash wear ~10 erases
  per sector per level; STM32F4: 10 000 cycles).
- No saves/settings, no USB keyboard/mouse (HID: SRAM has 72 bytes left), no music.
- Console background is a flat colour (gfx/conback.lmp not read).
- Shareware only tested; the registered pak is untested.

## Next steps

1. Printer results -> fix boot/USB/display first.
2. Printer results of `-xflash` (above); then decide whether the internal-only build stays.
   Possible: keep several levels in `/quake` (fewer rewrites), SPI5 DMA reads (now polled).
3. Without xFLASH: frame step 3 for monsters in pakprep (saves ~1/3 of frames), 4-bit
   lightmaps, or dropping mip 1 per level when it does not fit (quality cuts: ask Kerny).
4. Find RAM for MAXSPANS (span overflow) and USB HID (boot keyboard + mouse; tusb_config
   `CFG_TUH_HID`, hub already on: `CFG_TUH_HUB 1`, 4 devices).
5. Savegames on the stick (FatFs write) once reads are proven.
