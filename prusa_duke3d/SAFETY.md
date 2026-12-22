# Safety and review guide

A replacement firmware for a 3D printer controls heaters, motors and memories that hold the
printer's settings. This page lists what could go wrong, what this firmware does about it,
**where in the code that happens**, and how to check it yourself. Paths are relative to this
folder. The board code (`platform/xbuddy/`) is prusa_wolf3d's (prusa_doomed's), copied
unchanged except the linker script (data header, memory split), so the claims are theirs,
checked again here.

**What is compiled:** `platform/xbuddy/` (board), `port/` (our port: `xb_main.c`,
`duke_port.c`, `controls.c`, `script.c`), next-hack's engine `engine/buildengine/*.c` and
`engine/game/*.c`, `third_party/zlib` (inflate only), `third_party/tinyusb/src` (USB host,
xBuddy image only). Not compiled: `engine/game/audiolib/` and `engine/game/midi/` (a few
headers are included), `engine/mgm240_port/` (next-hack's MGM240 board layer, reference
only), `third_party/cmsis` (headers). The greps below cover everything compiled:

```bash
D="platform port engine/buildengine engine/game third_party/zlib third_party/tinyusb/src"
```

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
| 1 | **I2C2 (EEPROM) is never used.** | (no code) | `grep -rnE "I2C2\|0x40005800" $D` finds only comments |
| 2 | **SPI5 (external flash) is never used.** | (no code) | `grep -rnE "SPI5\|0x40015000" $D` finds only a comment |
| 3 | **Internal flash is never erased or programmed.** The only flash register written is `FLASH->ACR` (wait states); without `FLASH->KEYR` the flash controller stays locked. next-hack's engine caches tables and level data in the MCU's flash at run time: here a "store" only compares with the image the data pack brings (recorded by tools/cachegen under qemu when building) and stops on the error screen if it differs. `flashErasePage()` is empty. | `platform/xbuddy/board.c` `clock_init()`, `port/duke_port.c` `fl_put()`, `port/nh/internalFlash.h` | `grep -rnE "FLASH->" $D` finds only `FLASH->ACR`; `make bbf` runs the firmware under qemu in the printer's verify mode with the pack and the flash cache read-only (cache script, level end, death, sector tour); the PC host test maps the pack read-only |
| 4 | **OTP is only read** (the board's BOM id). | `platform/xbuddy/otp.c` `board_bom_id()` | read the function: `const volatile` reads only |
| 5 | **GT911 configuration is never written.** The only register written is the status register 0x814E (acknowledges a touch report). The write function refuses every other address. | `platform/xbuddy/touch.c` `touch_write_reg()` | `grep -n "touch_write_reg\|GT911_REG_STATUS" platform/xbuddy/touch.c` |
| 6 | **Backup SRAM is never touched.** | `platform/xbuddy/xbuddy.ld`, `board.c` | `grep -rnE "BKPSRAM\|BDRST\|0x40024000" $D` finds only a comment |
| 7 | **The bootloader's shared RAM (DXRAM, 0x20000000-0x200000FF) is not used for data.** The linker's RAM starts at 0x20000100. The one write is the "update" flag when you quit, as the official firmware's `M997`. | `platform/xbuddy/xbuddy.ld` `MEMORY`, `board.c` `board_reboot_to_bootloader()` | `grep -rn "DX_FW_UPDATE_FLAG" $D` |
| 8 | **No saved games, no saved settings.** The engine's writes to its "external flash" (settings, savegames, the save preview, a tile pointer backup) end in `extMemProgram()` / `extMemErase()`, which are empty. SAVE GAME, LOAD GAME and SAVE OPTIONS are greyed out; after a death the level is loaded again instead of a savegame. | `port/nh/ext_memory.h`, `engine/game/menues.c`, `engine/game/game.c` (`#ifdef XBUDDY`) | `grep -n "extMemProgram\|extMemErase" port/nh/ext_memory.h` (empty bodies); `grep -rn "extMemProgram\|extMemErase" engine/buildengine engine/game` lists every caller; `make host-test` runs a death |
| 9 | **Heaters stay off and stepper drivers stay disabled** for the whole session, set as the very first thing after reset, before the clocks (pins: prusa_doomed's SAFETY.md claim 9). The error screen runs `board_safe_state()` again. | `platform/xbuddy/safe_state.c` `board_safe_state()`, `port/xb_main.c` `error_screen()` | `grep -rnE "TIM3\|GPIOB, (0\|1)\b" $D` finds only the two lines of `board_safe_state()`; `make unit-test` checks exactly these pins, each at its level, and no other (xBuddy, XLBuddy for seven BOM ids) |
| 10 | **Fans (xBuddy): print fan off, hotend fan on while the nozzle is hot**, like the official firmware at idle. On a crash: hotend fan on. | `platform/xbuddy/fans.c` | `make unit-test` |
| 11 | **Nothing else is driven.** Used: SPI6 + DMA2 (display and LED chain), bit-banged I2C3 (touch, read only), TIM2 (speaker), ADC1 (nozzle thermistor, read only), OTG_HS (xBuddy's USB-A port, claim 16), GPIO for the knob and the pins above. The engine and the port touch no peripheral; the port reads SysTick for the time. TinyUSB touches only the OTG_HS registers, its interrupt and one sleep-mode clock bit (`RCC->AHB1LPENR`, the unused ULPI's). | `board.c` `board_init()`, `lcd.c`, `touch.c`, `audio.c`, `usb.c` | `grep -rn "RCC->A[HP]B[12]ENR" $D` lists every clock that gets turned on; `grep -rnE "\b(GPIO[A-K]\|RCC\|FLASH\|SPI[0-9]\|I2C[0-9]\|TIM[0-9]+\|DMA[0-9]\w*\|USART[0-9]\|UART[0-9]\|ADC[0-9]?\|PWR\|SCB\|NVIC\|SysTick\|IWDG\|RTC)\s*->" port engine/buildengine engine/game third_party/zlib` finds only two SysTick reads in `port/xb_main.c`; the same grep over `third_party/tinyusb/src` finds `RCC->AHB1LPENR` (only its OTG_HS line is built for the F427), an `SCB->CCR` read for chips with a data cache (built only with `CFG_TUH_MEM_DCACHE_ENABLE`, off) and a SEGGER SystemView `SCB->ICSR` read (built only with `CFG_TUSB_SYSVIEW`, off) |
| 12 | **The status LEDs only get colours**, written between frames with the backlight at 100 %. | `platform/xbuddy/leds.c`, `lcd.c` `lcd_write_leds()` | `grep -n "pin_set(SEL_PORT" platform/xbuddy/lcd.c` finds one line; `make unit-test` decodes the bits |
| 13 | **XL: the toolheads and the modular bed are never addressed.** No UART is set up. | (no code) | `grep -rnE "USART\|UART" $D` finds only next-hack's `USE_SHARED_USART 0` (off) |
| 14 | **The game data's virtual addresses are never accessed directly.** next-hack's engine sees the GRP at 0x40000000-0x41FFFFFF, its external flash: on the STM32 that is the peripheral space (I2C2, SPI5, FLASH and backup SRAM are in it). The engine reads it only through `extMem*()` / `xb_read()`, served from the pack in internal flash; writes go nowhere (claim 8). | `port/nh/ext_memory.h`, `port/duke_port.c` `xb_ext_read()` | the PC host test maps that range no-access (`port/host_main.c`), so a direct read or write crashes it: `make host-test` walks E1L1, ends the level, dies, visits all 257 sectors and quits without one |
| 15 | **The cachegen code does nothing on the printer.** The image also holds tools/cachegen's qemu entry (`xb_cachegen_entry`, Linux system calls by `svc 0`); only the qemu copy of the ELF starts there (`tools/make_data.py`, `objcopy --set-start`). On the printer reset goes to `Reset_Handler` and `main()`; the system calls run only on that entry's path (`xb_cachegen_c()`, `q_main()`) or when `in_qemu` is set, which only `q_main()` does. | `port/xb_main.c` | `grep -n "in_qemu = \|svc 0\|sys_call(" port/xb_main.c`; `grep -rn "xb_cachegen_entry\|xb_cachegen_c" $D Makefile tools` |
| 16 | **The USB-A port (xBuddy) only powers and reads a mouse or a keyboard.** Host on OTG_HS with its internal PHY (PB14/PB15, AF12); port power PD8 (off at start, on 200 ms after the host is up, as the official firmware), its over-current flag PD9 read only: low twice in a row switches the port off for good and stops on the error screen, as the official firmware. Only HID boot-protocol mice and keyboards are used (reports are read; the one write is a keyboard's Num Lock LED); no mass storage driver is built, so a USB stick is never read or written. The XLBuddy image has no USB code (its port's pins PF13 / PG8 are not touched). | `platform/xbuddy/usb.c`, `tusb_config.h`, `Makefile` (`ARM_USB`) | `grep -rnE "GPIO(B, 1[45]\|D, [89])\b" $D` finds only `usb.c`; `grep -n "CFG_TUH_MSC\|CFG_TUH_CDC\|CFG_TUH_VENDOR" platform/xbuddy/tusb_config.h` (all 0); `arm-none-eabi-nm build/duke-xl.elf \| grep -c "tuh_\|tusb_"` gives 0 |

## Getting back to the official firmware

Nothing above changes the bootloader, so the normal Prusa procedure always works: put the
official `.bbf` on a USB stick and flash it. Main menu > QUIT, or holding the knob for 10 s,
reboots straight into the bootloader's update mode.

The one permanent change is not made by this firmware: the bootloader only accepts
unsigned firmware after the "appendix" on the board has been broken off, which voids the
warranty.

## Not trusting the binary

Build it yourself (README): a `.bbf` is the code (`build/duke-xbuddy.bin`, XL:
`build/duke-xl.bin`) plus the data pack made from your own GRP and the flash cache recorded
under qemu. Two builds from the same commit, toolchain (arm-none-eabi-gcc 13.2.1, Python 3
with zlib 1.3, qemu-arm 8.2) and GRP give byte-identical `.bbf` files. The files of the
release `duke-v0.2.1` were made without the GRP, from the 0.2.0 release's data (HANDOFF.md, Done in
0.2.1): a build from the GRP can differ from them in an enemy view or two.

## Tests

| Command | What it runs |
|---|---|
| `make unit-test` | the board logic and the safe state of both boards, and the colours' byte order from the palette to the display, on a PC, compiled from the unchanged sources |
| `make GRP=... host-test` | the engine on a PC under ASan/UBSan (stops at the first error), the pack read-only and the game data's virtual addresses no-access: walk, level end, death, sector tour, quit, knob turning, weapons, mouse, keyboard, double tap (reports from the script into `port/controls.c`), colours |
| `make GRP=... bbf` | per board image: cachegen, then the firmware ELF under qemu-arm in the printer's verify mode (pack and flash cache read-only): cache script, level end, death, sector tour, knob turning, weapons, mouse, keyboard, double tap, colours; every flash store must match, stack and heap must fit the printer's |

What a PC cannot test: the display, touch, speaker, LED and USB hardware (TinyUSB and
`usb.c` run only on a printer), the bootloader hand-over and the frame rate. 0.1.0 ran on a
printer (plays smoothly enough; the knob did not turn the player, fixed in 0.1.1), so did
0.1.2 and 0.2.0 (a USB mouse and keyboard through a hub). 0.2.1 has not yet.
