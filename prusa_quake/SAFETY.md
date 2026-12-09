# Safety and review guide

This firmware runs on a 3D printer: heaters, motors, memories with the printer's settings.
Below: what could go wrong, what this firmware does about it, where in the code, and how to
check it. Paths are relative to this folder. The board code in `port/xbuddy/` is
prusa_wolf3d's (from prusa_doomed), the USB host is ZX_Spectrum_Emulator 0.1.5's.

**Unlike the other games, this one writes internal flash: a cache for the game data, in
sectors 10-23 (0x080C0000-0x081FFFFF). This needs Kerny's approval before any release.**
The `-cacheoff` builds contain no flash writer at all (see claim 3c).

**The `-xflash` builds (0.2.0+, xBuddy only, approved by Kerny) also write the external flash:
one file `/quake/cache.bin` in the official firmware's littlefs (section "xFLASH" below,
XFLASH.md option (a)). Their internal flash cache starts at sector 11 (the image uses 10).**

## What has to survive

| What | Where it lives | What could break it |
|---|---|---|
| Settings, calibration, Wi-Fi, statistics | ST25DV64K EEPROM on I2C2 | any write on I2C2 |
| Languages, resources, crash dumps | external W25X flash on SPI5 | any SPI5 traffic |
| Power-panic data | backup SRAM (0x40024000) | writing it |
| Touch configuration | GT911 registers 0x8047-0x8100 | writing them |
| Bootloader | internal flash sectors 0-4 (0x08000000-0x0801FFFF) | erasing/programming them |
| Board ID | OTP 0x1FFF7800 | programming OTP |
| Flash option bytes (write protection, readout protection, bank mode) | FLASH_OPTCR/OPTCR1 | writing them |
| The hardware | heaters, motors, fans | driving them |
| XL: toolheads, modular bed | own MCUs behind RS485 | commanding them |

## Claims

| # | Claim | Where | Check |
|---|---|---|---|
| 1 | I2C2 (EEPROM) is never used. | (no code) | `grep -rnE "I2C2\|0x40005800" port engine`: comments only |
| 2 | SPI5 (external flash) is never used by the game and `-cacheoff` builds; `-xflash` builds: see "xFLASH". | `Makefile` (`xflash*.c` only with `XFLASH=on`) | `arm-none-eabi-nm build/quake-xbuddy.elf \| grep -cE " (xf_\|xfh_\|lfs_)"` prints 0 (same for `-cacheoff`); `grep -rlnE "SPI5\|xfh_" port engine third_party/tinyusb third_party/fatfs`: only `port/xbuddy/xflash*` and a comment in `board.h` |
| 3 | **Internal flash is erased/programmed only in the cache region, only through one function pair.** Flash registers are written only in `flash_hal_stm32.c`; its two functions are called only by `flash_cache.c`; `fc_erase()`/`fc_program()` are called only by `xb_main.c` (`plat_flash_erase/program`, used by `port/pcache.c`). | `port/xbuddy/flash_hal_stm32.c`, `flash_cache.c` | `grep -rnE "FLASH->(KEYR\|CR)\|FLASH_CR_(PG\|SER\|STRT)" port engine third_party/tinyusb third_party/fatfs`: only `flash_hal_stm32.c`. `grep -rnE "hal_(erase_sector\|program)\(" port engine`: only `flash_hal.h`, `flash_hal_stm32.c`, `flash_cache.c`. `grep -rnE "fc_(erase\|program\|init)\(" port engine`: callers only in `xb_main.c` |
| 3a | **The choke point refuses everything outside sectors 10-23.** A sector is erased only if it is in the fixed list `allowed_sectors[]` (10-23) AND in `fc_layout[]` (the RM0090 dual-bank table with real addresses, bank 2 at 0x08100000; no address arithmetic) with matching number, AND its address range is at or above `__cache_start` (0x080C0000; `-xflash` 0x080E0000; linker), at or above the end of this firmware's image (`__flash_used_end`, linker, checked at run time) and below 0x08200000. Writes: word-aligned, inside the same range, every touched sector allowed. | `flash_cache.c` `fc_erase()`, `fc_program()`, `fc_range_ok()` | `make unit-test`: `flash_test` tries sectors -2..25 and writes around every boundary (bootloader, image end, cache start, bank 2, flash end, wrap-around, misaligned, SRAM, OTP, option bytes); only the cache passes, and the mock HAL never sees an address outside 0x080C0000-0x081FFFFF |
| 3b | **The cache is switched off entirely if anything is unexpected**: layout table inconsistent, cache start not sector 10 (or 11 for `-xflash`), firmware image reaching into the cache, flash size register (0x1FFF7A22) not 2048 KB, option bytes DB1M, BFB2 or SPRMOD set, any of sectors 10-23 write-protected. Then no erase or write passes and the firmware shows the hardware test screen instead of the game. | `flash_cache.c` `fc_init()`, `xb_main.c` `main()` | `flash_test` `test_init()` (nine bad cases, each disables everything) |
| 3c | **`-cacheoff` builds have no flash writer**: `flash_cache.c` and `flash_hal_stm32.c` are not compiled; the firmware runs a hardware test (display, knob, touch, beeper, USB speed). | `Makefile` `CACHE=off`, `xb_main.c` `test_screen()` | `arm-none-eabi-nm build/quake-xbuddy-cacheoff.elf \| grep -cE " (fc_erase\|fc_program\|hal_erase_sector\|hal_program)$"` prints 0 |
| 3d | The linker refuses an image reaching into the cache. | `port/xbuddy/xbuddy.ld` | `grep -n "ASSERT(__flash_used_end" port/xbuddy/xbuddy.ld` |
| 4 | **Option bytes are never written**, only `FLASH_OPTCR`/`OPTCR1` read (claim 3b). No write protection, readout protection or bank-mode change. | `flash_hal_stm32.c` `hal_optcr()` | `grep -rnE "OPTKEY\|OPTCR1? *(\\\|\|&\|\^)?=[^=]\|HAL_FLASH_OB\|OPTSTRT\|OPTLOCK" port engine third_party/tinyusb third_party/fatfs`: nothing |
| 5 | OTP is only read (BOM id). | `port/xbuddy/otp.c` | `grep -rnE "0x1FFF7800\|OTP_BASE" port engine`: `const volatile` reads |
| 6 | GT911 configuration is never written; only the status register 0x814E. | `port/xbuddy/touch.c` `touch_write_reg()` | `grep -n "touch_write_reg\|GT911_REG_STATUS" port/xbuddy/touch.c` |
| 7 | Backup SRAM is never touched. | (no code) | `grep -rnE "BKPSRAM\|BDRST\|0x40024000" port engine`: nothing |
| 8 | DXRAM (0x20000000-0x200000FF) is not used for data; RAM starts at 0x20000100. The one write is the update flag on quit, as prusa_doomed and the official `M997`. | `port/xbuddy/xbuddy.ld`, `board.c` `board_reboot_to_bootloader()` | `grep -rn "DX_FW_UPDATE_FLAG" port`; `grep -n "ORIGIN = 0x20000100" port/xbuddy/xbuddy.ld` |
| 9 | Heaters off, steppers disabled first thing after reset, again on the error screen. | `port/xbuddy/safe_state.c`, `xb_main.c` `error_screen()` | `grep -rnE "TIM3\|GPIOB, (0\|1)\b" port engine`: only `board_safe_state()`; `make unit-test` checks the pins |
| 10 | Fans as an idle official firmware (xBuddy); hotend fan on at a crash. | `port/xbuddy/fans.c` | `make unit-test` |
| 11 | The USB stick is never written: FatFs read-only, no `disk_write`. | `third_party/fatfs/ffconf.h`, `port/xbuddy/usb.c` | `grep -n "define FF_FS_READONLY" third_party/fatfs/ffconf.h` (1); `grep -rnE "disk_write\|tuh_msc_write10\|f_write" port engine`: nothing |
| 12 | Clocks turned on: GPIO, DMA2, CCM, PWR, ADC1 (read only), SPI6, TIM2, OTG_HS. Nothing else is driven. XL: no UART (toolheads never addressed). | `board.c`, `lcd.c`, `audio.c`, `usb.c` | `grep -rn "RCC->A[HP]B[12]ENR" port`; `grep -rnE "USART\|UART[0-9]" port engine`: nothing |
| 13a | **No silent resets.** `_exit()`/`abort()`/`assert()` and every fault show the error screen (faults on a fresh stack; MPU guard below the stack); the only resets are the user's quit, the click on the error screen and one restart after a flash cache error (`plat_cache_heal`, shown on screen, into the game, not the bootloader; a second error in a row shows the error screen). No heap: `malloc` is not linked. | `port/xbuddy/syscalls.c`, `board.c` `FAULT()`, `xb_main.c` `stack_guard()` | `grep -rnE "NVIC_SystemReset\|board_reboot" port`: `board.c` and three calls in `xb_main.c` (error screen click, `plat_quit`, `plat_cache_heal`); `arm-none-eabi-nm build/quake-xbuddy.elf \| grep -cE " (malloc\|abort\|__assert_func)$"` prints 0 |
| 13 | USB-A port power: PD8 (xBuddy) / PF13 (XL), low = on, as Prusa's `usbh_conf.cpp`. | `port/xbuddy/usb.c` | `grep -n "VBUS_P" port/xbuddy/usb.c` |

All greps above were run on commit `HEAD` of this folder (see CHANGELOG); results as stated.

## xFLASH (`-xflash` builds only)

The xBuddy's W25Q64 (8 MB, SPI5) holds the official firmware's crash dump, error message and
power-panic blocks (0-66, 0x000000-0x042FFF) and its littlefs (blocks 67-2047) with the GUI
resources, translations, web UI, ESP/MMU firmware, phase-stepping calibration, E2EE key
(XFLASH.md sections 1-2). The `-xflash` game adds one file to that littlefs.

| # | Claim | Where | Check (run for 0.2.0) |
|---|---|---|---|
| X1 | **One chip writer, only 0x043000-0x7FFFFF.** Only `xflash.c` sends commands (via `xflash_hal_stm32.c`); erase/program refuse below 0x43000, at/after 8 MB, across the end, misaligned erases, before `xf_init()` saw the W25Q64 IDs (0x90 EF 16 and 0x9F EF 40 17). Only commands 0x90, 0x9F, 0x05, 0x06, 0x03, 0x02 (page program, never across a page), 0x20 (4 KB erase): no 32/64 KB or chip erase, no status register writes. A refusal is an error screen. | `port/xbuddy/xflash.c`, `xb_main.c` `plat_xf_*` | `make unit-test` (`xflash_test`: OK). `grep -noE "xfh_xfer\(0x[0-9A-F]+\)\|cmd_addr\(0x[0-9A-F]+" port/xbuddy/xflash.c`: only 05 06 90 9F 03 02 20 (+FF dummies). `grep -rnE "xf_(program\|erase4k)\(" port engine`: callers only `xb_main.c` (`plat_xf_*`, SWD mode) |
| X2 | **Never formats, only official geometry.** littlefs v2.8.0 copied unmodified from the official 8.0.3 tree (`third_party/littlefs/.gitrepo`: commit f77214d1; sha256 lfs.c 55cc2ea6..., lfs.h b8516148...), config identical to `littlefs_flash_device.hpp`. Any mount error, `lfs_fs_stat` not disk 2.1 / 4096 x 1981 / name_max 255, or no `/resources_revision`: cache off, nothing written. | `port/xcache.c` `xcache_init()`, `mount()` | `grep -rn "lfs_format" port`: comments only; `arm-none-eabi-nm build/quake-xbuddy-xflash.elf \| grep -c " lfs_format$"` prints 0; `make xflash-test` "broken fs: ... image untouched" |
| X3 | **Only /quake is written.** Created/written/removed: `/quake`, `/quake/cache.bin`; the one exception is X5. | `port/xcache.c` | `grep -noE "lfs_(remove\|mkdir\|file_write\|rename)[^;]*" port/xcache.c`: QFILE, QDIR, the file handle, `/resources_revision` (X5); `make xflash-test`: `mkxflash check` "official files unchanged", blocks 0-66 unchanged |
| X4 | **Room for the official firmware.** The file is at most 3 MiB, at most total - non-/res files - 3.5 MiB, at most free - 256 KB; under 1.5 MiB possible: off. | `xcache_init()` | `make xflash-test` "too little free space: off, untouched" |
| X5 | **After an lfs error we caused: stop, let the official firmware repair.** No further call on that mount; fresh mount; remove `/resources_revision` (XFLASH.md 6(a): the official firmware then reinstalls `/res` from its .bbf on the USB stick, hash-checked); cache off until the next start; on-screen note to put the official .bbf on the stick. | `xcache.c` `fail()`, `xb_main.c` `plat_xcache_error()` | `make xflash-test` "chip error while writing" |
| X6 | **Power cuts while writing are harmless**: littlefs is copy-on-write; the file has a trailer (magic, key, length, checksum) written last and checked before reuse. | `xcache_commit()` | `make xflash-test`: six random power cuts, every next start plays with zero stick reads and official files unchanged |
| X7 | **Removable.** Knob held at the "flash cache" line, or quitting with "DELETE" (default): `/quake` removed. ST-Link backup/restore of the whole chip: `tools/xflash_swd.py` (HANDOFF.md). | `xb_main.c` `quit_xflash()`, `xdump_mode()` | `make xflash-test` "delete removes /quake" |
| X8 | **XL/MINI never get it**: `-xflash` bbfs are packed for mk4, mk3.5, coreone, coreonel only. | `Makefile` `bbf` | `ls build/*xflash*.bbf` |

## Getting back to the official firmware

- Flash the official `.bbf` from a USB stick. Quit (hold the knob 10 s in game, 2-3 s on the
  boot/test screens) reboots into the bootloader's update mode, as prusa_doomed.
- The bootloader (sectors 0-4) is never erased or written (claim 3a). It writes the whole
  new image itself; the official firmware's linker gives it 0x08020200 + 1919 K, so it
  overwrites whatever of our cache lies in its way.
- Nothing of ours matters to the official firmware afterwards: it stores nothing in internal
  flash. In Prusa-Firmware-Buddy 8.0.3 the only internal-flash writers are
  `src/bootloader/bootloader_update.cpp` (updating the bootloader) and
  `src/bootloader/bootloader.cpp` `fw_invalidate()`; neither reads data beyond the image.
  Leftover cache bytes in sectors above the new image are never read.
- Recovery if our own image were ever damaged: the bootloader does not run the app's code to
  flash a `.bbf`. `fw_invalidate()` in the official firmware erases the app's first sector
  on purpose and relies on exactly this: the bootloader then finds no valid firmware and
  asks for one from USB. Our flash writer cannot reach the image anyway (claims 3a, 3d).

- `-xflash`: `/quake/cache.bin` stays in the official littlefs unless deleted (quit ->
  DELETE, or knob held at start). Nothing in the official firmware lists the fs root; the
  file only costs space (XFLASH.md 2). Before the first `-xflash` test: ST-Link backup of
  the whole chip (HANDOFF.md). Full restore without ST-Link: official Hard Reset with the
  official .bbf on USB (loses calibration/settings, XFLASH.md 3).

### What the official firmware can restore by itself (and what not)

If the xFLASH littlefs ever gets damaged, the official firmware does not repair it: on any
mount error other than an IO error it FORMATS the whole littlefs (XFLASH.md). Afterwards:

| Data in xFLASH | Restored by the official firmware? |
|---|---|
| GUI resources, fonts, translations, web UI (`/res`) | yes, reinstalled from the official .bbf on the USB stick |
| Phase-stepping calibration (`/phase_step_*`) | no: run the calibration again |
| Custom Connect CA certificate (`/connect/connect.der`, only if the user ever copied one from USB) | no: copy it from the USB stick again |
| E2EE printer key (`/e2ee/`, only if generated in the menu) | no: the key is gone for good; a new one only on request in the menu |
| Printer settings (network, language, offsets, Connect registration) | not in xFLASH (I2C EEPROM), the game never touches them |

The game is built so this does not happen (X2-X6: never formats, writes only `/quake`,
power-cut safe), but a damaged fs would cost the three "no" rows. Hence: ST-Link backup of
the whole chip before the first `-xflash` start (HANDOFF.md, `tools/xflash_swd.py backup`,
twice, compare); with the backup everything above is recoverable. A bare board outside a
printer has no calibration and usually no E2EE key, so the risk there is small.

## Not trusting the binary

Build it yourself (README). Two clean builds from the same commit with arm-none-eabi-gcc
16.2.0 give byte-identical `.bbf` files (checked for all fourteen files of 0.2.0).

## Tests

| Command | What |
|---|---|
| `make unit-test` | flash driver range checks (mock HAL); fans, LEDs, safe state pins |
| `make LIB32=... DATA=.../id1 host-test` | the engine on a PC (ASan/UBSan) with the same flash-cache code (`port/pcache.c`) over an emulated sector layout |
| `make ... cache-test` | internal flash cache heals after power cuts, garbage, a write that does not stick |
| `make ... xflash-test` | xFLASH cache on an emulated W25Q64 with an official-like littlefs (`mkxflash`): zero stick reads, official files and blocks 0-66 unchanged, reuse, power cuts, broken fs left alone, low space, chip error, delete |
