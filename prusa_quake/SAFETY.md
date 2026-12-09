# Safety and review guide

This firmware runs on a 3D printer: heaters, motors, memories with the printer's settings.
Below: what could go wrong, what this firmware does about it, where in the code, and how to
check it. Paths are relative to this folder. The board code in `port/xbuddy/` is
prusa_wolf3d's (from prusa_doomed), the USB host is ZX_Spectrum_Emulator 0.1.5's.

**Unlike the other games, this one writes internal flash: a cache for the game data, in
sectors 10-23 (0x080C0000-0x081FFFFF). This needs Kerny's approval before any release.**
The `-cacheoff` builds contain no flash writer at all (see claim 3c).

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
| 2 | SPI5 (external flash) is never used. | (no code) | `grep -rnE "SPI5\|0x40015000" port engine`: a comment only |
| 3 | **Internal flash is erased/programmed only in the cache region, only through one function pair.** Flash registers are written only in `flash_hal_stm32.c`; its two functions are called only by `flash_cache.c`; `fc_erase()`/`fc_program()` are called only by `xb_main.c` (`plat_flash_erase/program`, used by `port/pcache.c`). | `port/xbuddy/flash_hal_stm32.c`, `flash_cache.c` | `grep -rnE "FLASH->(KEYR\|CR)\|FLASH_CR_(PG\|SER\|STRT)" port engine third_party/tinyusb third_party/fatfs`: only `flash_hal_stm32.c`. `grep -rnE "hal_(erase_sector\|program)\(" port engine`: only `flash_hal.h`, `flash_hal_stm32.c`, `flash_cache.c`. `grep -rnE "fc_(erase\|program\|init)\(" port engine`: callers only in `xb_main.c` |
| 3a | **The choke point refuses everything outside sectors 10-23.** A sector is erased only if it is in the fixed list `allowed_sectors[]` (10-23) AND in `fc_layout[]` (the RM0090 dual-bank table with real addresses, bank 2 at 0x08100000; no address arithmetic) with matching number, AND its address range is at or above `__cache_start` (0x080C0000, linker), at or above the end of this firmware's image (`__flash_used_end`, linker, checked at run time) and below 0x08200000. Writes: word-aligned, inside the same range, every touched sector allowed. | `flash_cache.c` `fc_erase()`, `fc_program()`, `fc_range_ok()` | `make unit-test`: `flash_test` tries sectors -2..25 and writes around every boundary (bootloader, image end, cache start, bank 2, flash end, wrap-around, misaligned, SRAM, OTP, option bytes); only the cache passes, and the mock HAL never sees an address outside 0x080C0000-0x081FFFFF |
| 3b | **The cache is switched off entirely if anything is unexpected**: layout table inconsistent, cache start not sector 10, firmware image reaching into the cache, flash size register (0x1FFF7A22) not 2048 KB, option bytes DB1M, BFB2 or SPRMOD set, any of sectors 10-23 write-protected. Then no erase or write passes and the firmware shows the hardware test screen instead of the game. | `flash_cache.c` `fc_init()`, `xb_main.c` `main()` | `flash_test` `test_init()` (nine bad cases, each disables everything) |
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

## Not trusting the binary

Build it yourself (README). Two clean builds from the same commit with arm-none-eabi-gcc
16.2.0 give byte-identical `.bbf` files (checked for all ten files of 0.1.2).

## Tests

| Command | What |
|---|---|
| `make unit-test` | flash driver range checks (mock HAL); fans, LEDs, safe state pins |
| `make LIB32=... DATA=.../id1 host-test` | the engine on a PC (ASan/UBSan) with the same flash-cache code (`port/pcache.c`) over an emulated sector layout |
