# Safety and review guide

A replacement firmware for a 3D printer controls heaters, motors and memories that hold the
printer's settings. This page lists what could go wrong, what this firmware does about it,
**where in the code that happens**, and how to check it yourself. Paths and line numbers
refer to this repository.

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
| Status LEDs and backlight | four WS2811-type drivers behind the display (colours only, forgotten at power off) | nothing permanent; a wrong backlight value would make the screen dark until the next start |
| XL: toolheads and modular bed | their own MCUs and firmware, behind RS485 | flashing or commanding them |

The XLBuddy has the EEPROM, the external flash and the touch controller on the same buses as
the xBuddy (Prusa-Firmware-Buddy, `include/device/stm32f4/device/peripherals.hpp`), so
claims 1, 2 and 5 hold for both boards.

## The claims, one by one

| # | Claim | Where | Check it |
|---|---|---|---|
| 1 | **I2C2 (EEPROM) is never used.** No driver, no register access. | (no code) | `grep -rnE "I2C2\|0x40005800" platform engine` finds only comments |
| 2 | **SPI5 (external flash) is never used.** | (no code) | `grep -rnE "SPI5\|0x40015000" platform engine` finds only comments |
| 3 | **Internal flash is never erased or programmed.** The only flash register written is `FLASH->ACR` (wait states). The bootloader does all flashing. | `platform/xbuddy/board.c` `clock_init()` | `grep -rnE "FLASH->(KEYR\|CR\|OPTKEYR\|OPTCR)\|FLASH_CR_PG" platform engine` finds nothing |
| 4 | **OTP is only read** (the board's BOM id: the fan polarity on the xBuddy; the speaker pin, the STEP pins and the LED strip switch on the XLBuddy). Programming OTP needs the flash programming sequence from claim 3, which does not exist here. | `platform/xbuddy/otp.c` `board_bom_id()` | read the function: `const volatile` reads only |
| 5 | **GT911 configuration is never written.** The only register written is the status register 0x814E (writing 0 acknowledges a touch report, nothing is stored). The write function refuses every other address. | `platform/xbuddy/touch.c` `touch_write_reg()` | `grep -n "touch_write_reg\|GT911_REG_STATUS" platform/xbuddy/touch.c` |
| 6 | **Backup SRAM is never touched.** Its clock is never enabled, it is outside the linker script's memory map, the backup domain is never reset. | `platform/xbuddy/xbuddy.ld`, `board.c` `reset_peripherals()` | `grep -rnE "BKPSRAM\|BDRST\|0x40024000" platform engine` finds only comments |
| 7 | **The bootloader's shared RAM (DXRAM, 0x20000000-0x200000FF) is not used for data.** The linker's RAM starts at 0x20000100. The one write is the "update" flag when you quit, the same thing the official firmware's `M997` does. | `xbuddy.ld` line 18, `board.c` `board_reboot_to_bootloader()` | `grep -rn "DX_FW_UPDATE_FLAG" platform` |
| 8 | **No saved games, no saved settings.** The engine's save functions do nothing and loads return zeros; the Load/Save Game menus are not even compiled in. | `engine/include/gba_functions.h` `SaveSRAM()` / `LoadSRAM()`, `engine/source/m_menu.c` | read the two functions; `grep -n "ifndef XBUDDY // no saved games" engine/source/m_menu.c` |
| 9 | **Heaters stay off and stepper drivers stay disabled** for the whole session. Set as the very first thing after reset, before the clocks. xBuddy: hotend heater PB1 = 0, bed heater PB0 = 0, HEATER_ENABLE PG10 = 0, stepper enables PB9/PB8/PD10 = 1 (disabled), TMC chip selects inactive, CORE One extension power PG2 = 0. XLBuddy (no heater on the board): stepper enables PB9/PB8 = 1, TMC chip selects PG15/PB5/PG10 = 1, STEP pins low, CPU fan PD14 = 0, per BOM the speaker pin low and the side LED strip quiet (its switch on the front LEDs, or its data line low). Nothing ever changes these pins again, and the error screen runs `board_safe_state()` once more. | `platform/xbuddy/safe_state.c` `board_safe_state()`, `system_glue.c` `error_screen()` | `grep -rnE "TIM3\|GPIOB, (0\|1)\b" platform` finds only the two lines of the xBuddy's `board_safe_state()`: no PWM, no other use of the heater pins. `make unit-test` checks that exactly these pins are set, each at its level, and no other: the xBuddy, and the XLBuddy for BOM 0, 4, 5, 8, 9, 10 and 255. |
| 10 | **Fans (xBuddy): print fan off, hotend (heatbreak) fan on while the nozzle is hot**, like the official firmware at idle, which never stops it above 45 °C. The nozzle thermistor (PC0, ADC1 channel 10) is only read, 16 samples averaged: on from 45 °C (1 s at full speed, then 50 % software PWM at 20 Hz), off below 40 °C. Unplugged it reads cold (off), shorted it reads hot (on). Polarity from the BOM id, the official firmware's rule: BOM < 37 inverts. A wrong guess means both fans at full speed when cold (loud, harmless, easy to notice) and still 50 % while hot, since a 50 % square wave is the same either way. On a crash: heatbreak fan on, print fan off, no longer watching the nozzle. The XLBuddy has no fans of its own (they are on the toolheads, claim 13): `fans.c` does nothing there. | `platform/xbuddy/fans.c`, `board.c` `nozzle_adc_init()` / `nozzle_adc_read()` | `make unit-test` checks BOM parsing, polarity, the temperature limits, the hysteresis and the 50 % (the same pin pattern for both polarities) |
| 11 | **Nothing else is driven.** Peripherals the bootloader may leave running are reset at start (like Prusa's own `SystemInit`); this resets the MCU's registers, not the chips on the board, and starts no bus traffic. Used: SPI6 + DMA2 (display, and between frames the LED chain of claim 12 on the same wires), bit-banged I2C3 (touch, read only), TIM2 (speaker; on XLBuddy boards before BOM 9, except BOM 4, its interrupt toggles the speaker on PD5), ADC1 (nozzle thermistor, read only, xBuddy only), GPIO for the knob and the pins above. | `board.c` `board_init()`, `lcd.c`, `touch.c`, `audio.c` | `grep -rn "RCC->A[HP]B[12]ENR" platform` lists every clock that gets turned on |
| 12 | **The status LEDs under the display only get colours.** A chain of four WS2811-type drivers on the display's SPI6 MOSI, listening while the display's chip select PD11 is high: three RGB LEDs, then the backlight (green channel of the fourth). Each write sends red for a hit (or 0) on the three LEDs, yellow (255, 255, 0, the official warning colour) on the middle one while a gun fires, and the backlight at 100 %, what the official firmware sets at start, so a glitch can't keep the screen dark. Written between frames, only when the colour changes, in the order of the official `GuiLedsWriter::write`: 10.5 MHz, an ILI9488 NOP so MOSI ends low, PD11 high, the bits by DMA, PD11 low, full speed again. PD11 is high only inside that function, and the error screen selects the display first. The drivers store nothing; the bootloader and the official firmware set them again. `make CFLAGS_EXTRA=-DLEDS=0` builds without any LED write. | `platform/xbuddy/leds.c`, `lcd.c` `lcd_write_leds()` / `lcd_select()` | `grep -n "pin_set(SEL_PORT" platform/xbuddy/lcd.c` finds one line; `make unit-test` decodes the bits the way a WS2811 reads them: pulse lengths, colour order, backlight 255 in every write, the latch gap, no write without a change, the red held and faded, yellow only in the middle |
| 13 | **XL: the toolheads and the modular bed are never addressed.** No UART is set up at all, so nothing goes out on RS485, and the I/O expanders on I2C2 are never touched (claim 1). Without messages from the main board they restart after 30 s (`MODBUS_WATCHDOG_TIMEOUT`, Prusa-Firmware-Buddy `src/puppy/*/PuppyConfig.hpp`) with the heaters off, as during a firmware update, and each toolhead runs its heatbreak fan itself. The official firmware takes them over again after the way back. | (no code) | `grep -rnE "USART\|UART" platform` finds nothing |

## Getting back to the official firmware

Nothing above changes the bootloader, so the normal Prusa procedure always works: put the
official `.bbf` on a USB stick and flash it. **Main menu > QUIT GAME** (or holding the knob
for 10 s) reboots straight into the bootloader's update mode. The settings come back with
the official firmware because they were never touched.

The one permanent change is not made by this firmware: the bootloader only accepts
unsigned firmware after the "appendix" on the xBuddy (XL: XLBuddy) board has been broken
off, which voids the warranty.

## Not trusting the binary

Build it yourself (see README): the `.bbf` files are the engine binary plus the game data
from your own `doom1.wad`. `build/doom-xbuddy.bin` (XL: `build/doom-xl.bin`) is the code;
the rest is data.

The build is reproducible: a fresh copy of this repository built with the same toolchain
(arm-none-eabi-gcc 13.2.1, Ubuntu 24.04 packages) and the same `doom1.wad` (shareware v1.9,
4196020 bytes, MD5 `f0cefca49926d00903cf57551d901abe`) gives byte-identical `.bbf` files, so
you can compare the SHA-256 of a `.bbf` you were given with your own build.

## Tests

| Command | What it runs |
|---|---|
| `make unit-test` | knob logic (click, hold 1 s, hold 10 s, double click), touch logic (next weapon, the test cheat), fan logic (BOM parsing, polarity, nozzle temperature, PWM), the LED bit stream (decoded like a WS2811 reads it) and the safe state of both boards (exactly the listed pins at their levels and no other; the XLBuddy for seven BOM ids, with 18 pins it must never touch) on a PC, compiled from the unchanged sources |
| `make IWAD=doom1.wad host-test` | the engine with the real game data on a PC, RAM capped at the board's: title, menus, every map in the data in the order of play, clicks = shots, a door opened by a click, intermissions, finale, the ending (spoilers: `tools/host_test/host.c`), the touch test cheat (in a level only), QUIT GAME |
| `make IWAD=doom1.wad audio-preview` | renders the speaker output to WAV, checks the music keeps looping and the fanfare's tones are the approved ones |

What a PC cannot test: the display, touch, speaker and LED hardware, the bootloader hand-over,
and anything on a real XL (not tried yet).
