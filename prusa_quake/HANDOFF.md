# prusa_quake handoff

State 0.1.1: builds, PC test passes, MINI404 runs the demo (with the cache check forced on).
On a printer (MK4, Kerny): 0.1.0 `-cacheoff` all OK (USB 821 KB/s sequential, 3.01 ms per
random 1 KB read); 0.1.0 game reset-looped after "engine init" (rand() -> malloc -> assert ->
_exit -> reboot to bootloader; fixed in 0.1.1, see CHANGELOG). Memory and data numbers:
DETAILS.md. Safety: SAFETY.md (flash cache needs Kerny's approval).

## Build

```bash
make DATA=../../data/quake/id1 data      # build/PAK0SLIM.PAK (pakprep.py + pakconv)
make bbf ; make bbf CACHE=off            # 5 printers x {game, -cacheoff}
make unit-test
# PC test: 32-bit (the engine assumes 32-bit pointers), ASan/UBSan. Needs gcc multilib or
# the Arch packages lib32-glibc + lib32-gcc-libs extracted somewhere (bsdtar -xf), LIB32=that dir.
make LIB32=~/Projects/prusa_arcade_work/ref/lib32 DATA=../../data/quake/id1 host-test
make ... host-test SCRIPT=demos.txt      # timedemo demo1-3
```

PC test: `build/host/run.log` (`mem` line per map: engine flash, copied bytes, models,
stick reads, zone free, renderer peaks), `build/host/shots`, `build/host/contact-sheet.png`.
`QHOST_REGION=0x08020000` (hex) emulates a bigger cache; `QHOST_TRACE=file` logs every stick
read (offset, length, playing).

## Layout

| Path | What |
|---|---|
| `engine/` | MG24Quake (`ref` commit in CHANGELOG of the import); runs its WIN32 (PC) paths on the printer too; changes marked `prusa_quake` |
| `port/` | `sys_port.c` (Sys_/VID_/IN_ glue), `snd_beep.c`, `pcache.c` (flash cache + stick reads), `data_port.c` (what goes to flash), `plat.h` (platform API) |
| `port/xbuddy/` | board (from prusa_wolf3d), `usb.c` (ZX 0.1.5), `xb_main.c` (main, display, controls, boot screen, qdbg, test screen), `flash_cache.c` + `flash_hal_stm32.c` (the only flash writer) |
| `tools/` | `pakprep.py`, `pakconv/`, `pack_bbf.py`, `host_test/`, `unit_test/`, `level_sizes.py` (old log format) |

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

## Printer test, in this order

Report for each step: photo of the screen, and what the status lines say.

0. **0.1.1 game bbf** first (0.1.0 `-cacheoff` passed). Photo of the boot screen, especially
   the first lines (reset cause, "previous boot ended at ...") and the last "step:" line,
   if it stops or resets again.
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
block: `arm-none-eabi-nm build/quake-xbuddy.elf | grep qdbg` (0.1.1: 0x200001c4), then
`read32 0x200001c4 32`. Breadcrumb: `read32 0x10000000 16` (magic 'QCB1', sum, boots, stage,
progress, ms, step string address, fault number, CFSR, HFSR, MMFAR, BFAR, PC, LR). Words: magic 'QDBG', stage (1 reset, 2 safe, 3 LCD, 4 USB, 5 stick,
6 pak, 7 cache, 8 engine, 9 level, 10 playing, 0xEE fatal), error, ms, frames, fps x10,
pak size, cache bytes, stick misses, stick reads, USB IRQs, flash erases, cache bytes free,
last frame ms, last present ms, stack bytes never used, then 64 chars of the fatal message.
Useful: stage + msg after a hang; fps/frame_ms/present_ms for speed; stack_free (< 1 KB =
danger); usb_reads growth per second.

## Known issues

- Game not yet seen running on hardware: flash erase stalls (interrupts off up to ~2 s per
  128 KB sector; the IWDG is kicked from RAM), display speed are guesses.
- Stack: 24 KB in CCM. MINI404 overflowed it during a map load before the sub-model buffer
  moved; now the MPU guard turns any overflow into a MemManage error screen (MMFAR in the
  guard, just below `_sstack`).
- The 1280 KB cache is too small for whole levels: model frames (and on start..e1m6 some
  lightmap/texture pieces) are read from the stick while playing: expect low fps.
- RAM: 256 KB vs MG24Quake's 276 KB. Cuts in DETAILS; 3.6 % of frames lose their bottom part
  (span overflow); stack ~24 KB with ~0.5 KB margin by estimate (`qdbg.stack_free`).
- Every level start erases and rewrites the level part of the cache (flash wear ~10 erases
  per sector per level; STM32F4: 10 000 cycles).
- No saves/settings, no USB keyboard (HID left out for RAM), no music.
- Shareware only tested; the registered pak is untested.

## Next steps

1. Printer results -> fix boot/USB/display first.
2. Shrink model frames in `tools/pakprep.py` (fewer frames or a frame step for the big
   monsters, or 3-byte vertices) so models fit in flash; then fewer stick reads.
3. Keep the cache between levels when the same data is needed (no erase if unchanged).
4. Find RAM for MAXSPANS (span overflow) and the USB keyboard.
5. Savegames on the stick (FatFs write) once reads are proven.
