# Safety and review guide

A replacement firmware for a 3D printer controls heaters, motors and memories that hold the
printer's settings. This page lists what could go wrong, what this firmware does about it,
**where in the code that happens**, and how to check it yourself. Paths are relative to this
folder. The board code (`platform/xbuddy/`) is prusa_wolf3d's (prusa_doomed's), copied
unchanged except the linker script's data header, so the claims are theirs, checked again
here.

**State 0.0.x:** only the board test stub (`port/main.c`) is compiled. `engine/` is vendored
source that is NOT built yet; `engine/mgm240_port/` is the MGM240 port kept for reference only
and will never be built (it drives that board's SPI flash and radio). The checks below grep
`platform port`, i.e. the code that runs; when the engine gets built, extend every grep to
the compiled engine files and re-check claim 8.

## What has to survive

| What | Where it lives | What could break it |
|---|---|---|
| Settings, calibration, Wi-Fi, Prusa Connect, statistics | ST25DV64K EEPROM on I2C2 | any write on I2C2 |
| Languages, resources, crash dumps | external W25X flash on SPI5 | any SPI5 traffic |
| Power-panic data | backup SRAM (0x40024000) | writing it, resetting the backup domain |
| Touch screen configuration | GT911 registers 0x8047-0x8100 (non-volatile in the chip) | writing them |
| Bootloader | internal flash 0x08000000-0x0801FFFF | any flash erase/program |
| Board ID data | OTP area 0x1FFF7800 | programming OTP |
| The hardware itself | heaters, motors, fans | driving them |
| Status LEDs and backlight | four WS2811-type drivers behind the display (colours only) | nothing permanent |
| XL: toolheads and modular bed | their own MCUs and firmware, behind RS485 | flashing or commanding them |

## The claims, one by one

| # | Claim | Where | Check it |
|---|---|---|---|
| 1 | **I2C2 (EEPROM) is never used.** | (no code) | `grep -rnE "I2C2\|0x40005800" platform port` finds only comments |
| 2 | **SPI5 (external flash) is never used.** | (no code) | `grep -rnE "SPI5\|0x40015000" platform port` finds only a comment |
| 3 | **Internal flash is never erased or programmed.** The only flash register written is `FLASH->ACR` (wait states). The game data is read from flash, never written. | `platform/xbuddy/board.c` `clock_init()` | `grep -rnE "FLASH->(KEYR\|CR\|OPTKEYR\|OPTCR)\|FLASH_CR_PG" platform port` finds nothing; the host test maps the data read-only, so a write would crash it |
| 4 | **OTP is only read** (the board's BOM id). | `platform/xbuddy/otp.c` `board_bom_id()` | read the function: `const volatile` reads only |
| 5 | **GT911 configuration is never written.** The only register written is the status register 0x814E (acknowledges a touch report). The write function refuses every other address. | `platform/xbuddy/touch.c` `touch_write_reg()` | `grep -n "touch_write_reg\|GT911_REG_STATUS" platform/xbuddy/touch.c` |
| 6 | **Backup SRAM is never touched.** | `platform/xbuddy/xbuddy.ld`, `board.c` | `grep -rnE "BKPSRAM\|BDRST\|0x40024000" platform port` finds only a comment |
| 7 | **The bootloader's shared RAM (DXRAM, 0x20000000-0x200000FF) is not used for data.** The linker's RAM starts at 0x20000100. The one write is the "update" flag when you quit, as the official firmware's `M997`. | `platform/xbuddy/xbuddy.ld` line 18, `board.c` `board_reboot_to_bootloader()` | `grep -rn "DX_FW_UPDATE_FLAG" platform port` |
| 8 | **No saved games, no saved settings.** The stub has no engine. TODO for the port: the MGM240 engine saves games and options to its external flash (`engine/mgm240_port/extMemory.c`, `internalFlash.c`); those paths must become no-ops (or RAM only), never the printer's flash. | `port/main.c` | `grep -rn "internalFlash\|extMemory" port platform` finds nothing |
| 9 | **Heaters stay off and stepper drivers stay disabled** for the whole session, set as the very first thing after reset, before the clocks (pins: prusa_doomed's SAFETY.md claim 9). The error screen runs `board_safe_state()` again. | `platform/xbuddy/safe_state.c` `board_safe_state()`, `port/main.c` `error_screen()` | `grep -rnE "TIM3\|GPIOB, (0\|1)\b" platform port` finds only the two lines of `board_safe_state()`; `make unit-test` checks exactly these pins, each at its level, and no other (xBuddy, XLBuddy for seven BOM ids) |
| 10 | **Fans (xBuddy): print fan off, hotend fan on while the nozzle is hot**, like the official firmware at idle. On a crash: hotend fan on. | `platform/xbuddy/fans.c` | `make unit-test` |
| 11 | **Nothing else is driven.** Used: SPI6 + DMA2 (display and LED chain), bit-banged I2C3 (touch, read only), TIM2 (speaker), ADC1 (nozzle thermistor, read only), GPIO for the knob and the pins above. | `board.c` `board_init()`, `lcd.c`, `touch.c`, `audio.c` | `grep -rn "RCC->A[HP]B[12]ENR" platform port` lists every clock that gets turned on |
| 12 | **The status LEDs only get colours**, written between frames with the backlight at 100 %. | `platform/xbuddy/leds.c`, `lcd.c` `lcd_write_leds()` | `grep -n "pin_set(SEL_PORT" platform/xbuddy/lcd.c` finds one line; `make unit-test` decodes the bits |
| 13 | **XL: the toolheads and the modular bed are never addressed.** No UART is set up. | (no code) | `grep -rnE "USART\|UART" platform port` finds nothing |

## Getting back to the official firmware

Nothing above changes the bootloader, so the normal Prusa procedure always works: put the
official `.bbf` on a USB stick and flash it. Holding the knob for 10 s reboots straight into the bootloader's update mode.

The one permanent change is not made by this firmware: the bootloader only accepts
unsigned firmware after the "appendix" on the board has been broken off, which voids the
warranty.

## Not trusting the binary

Build it yourself (README): the `.bbf` files are the code (`build/duke-xbuddy.bin`, XL:
`build/duke-xl.bin`); no game data yet. Two
builds from the same commit, toolchain (arm-none-eabi-gcc 16.2.0) and files give
byte-identical `.bbf` files.

## Tests

| Command | What it runs |
|---|---|
| `make unit-test` | the board logic and the safe state of both boards on a PC, compiled from the unchanged sources |

What a PC cannot test: the display, touch, speaker and LED hardware, the bootloader
hand-over, the frame rate, and anything on a real printer (not tried yet).
