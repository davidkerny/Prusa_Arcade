# Safety and review guide

A replacement firmware for a 3D printer controls heaters, motors and memories that hold the
printer's settings. This page lists what could go wrong, what this firmware does about it,
**where in the code that happens**, and how to check it yourself. Paths are relative to this
folder.

Shove it in first and read up on it afterwards: that is how half of Brno got its children. Here you read first.

**State 0.0.14: two firmwares.** The **game** (`make game-bbf` ->
`build/prusa_carma-<printer>-<version>.bbf`): one race of the freeware demo, unpacked from a snapshot
in the image. And the **render demo** (`make bbf` -> `...-renderdemo.bbf`, `...-x87double.bbf`):
BRender's synthetic scenes, no game. Both for the xBuddy boards (MK4, MK3.5, CORE One, CORE One L) and, as
programs of their own, for the XL's XLBuddy (`make XL=1 game-bbf`, `make bbf-xl`). The board code
(`platform/xbuddy/`) is prusa_duke3d's (prusa_wolf3d's, prusa_doomed's), copied unchanged except the linker
script, so the claims are theirs, checked again here.

**What the firmwares compile:** `platform/xbuddy/*.c` (board; the game without `usb.c`), BRender
(`engine/brender/`); the render demo `port/xb_demo.c`, `xb_controls.c`, `demo_scene.c`, `mem_track.c`,
`br_host_null.c` and TinyUSB (`third_party/tinyusb/src`); the game Dethrace (`engine/dethrace/`),
`port/xb_boot.c`, `xb_game.c`, `xb_game_io.c`, `xb_log.c`, `xb_dispatch.c`, `xb_heap.c`,
`xb_syscalls.c`, `printer_view.c`, `comments.c` and the rest of `PORT_SRC` in the Makefile. The game's ELF
also holds the code that loads the race on a PC's emulator (`plat_host.c`, `emu_posix.c`, ...): its addresses
lie outside the chip's flash, `tools/printer/build_image.py` leaves it out, and a jump there is a bus
fault. The greps below cover all of `platform`, `port`, `engine` and TinyUSB:

```bash
D="platform port engine third_party/tinyusb/src"
```

"Boot test": `make boot-test` boots the finished image on an emulated board (`tools/printer/boot_test.py`)
and plays; it stops with an error at any write to a peripheral that is not on its list (`ALLOWED`),
to the flash controller but for its wait states, to the heater and stepper pins against
`board_safe_state()`, and to the touch controller's configuration.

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

Think of this table as the list of things in your flat that the plumber is not allowed to piss on.

## The claims, one by one

Do not take our word for any of it; we are people who spend our evenings running over pixels, and our
character references are shit.

| # | Claim | Where | Check it |
|---|---|---|---|
| 1 | **I2C2 (EEPROM) is never used.** | (no code) | `grep -rnE "I2C2\|0x40005800" $D` finds only comments |
| 2 | **SPI5 (external flash) is never used.** | (no code) | `grep -rnE "SPI5\|0x40015000" $D` finds only a comment |
| 3 | **Internal flash is never erased or programmed.** The only flash register written is `FLASH->ACR` (wait states); without `FLASH->KEYR` the flash controller stays locked. The game keeps variables it takes for read-only in the flash: should it write one after all, the locked controller ignores the write. | `platform/xbuddy/board.c` `clock_init()` | `grep -rnE "FLASH->" $D` finds only `FLASH->ACR`; boot test |
| 4 | **OTP is only read** (the board's BOM id). | `platform/xbuddy/otp.c` | read the function: `const volatile` reads only |
| 5 | **GT911 configuration is never written.** The only register written is the status register 0x814E (acknowledges a touch report). | `platform/xbuddy/touch.c` `touch_write_reg()` | `grep -n "touch_write_reg\|GT911_REG_STATUS" platform/xbuddy/touch.c` |
| 6 | **Backup SRAM is never touched.** | `platform/xbuddy/xbuddy.ld`, `board.c` | `grep -rnE "BKPSRAM\|BDRST\|0x40024000" $D` finds only a comment |
| 7 | **The bootloader's shared RAM (DXRAM, 0x20000000-0x200000FF) is not used for data.** The linker's RAM starts at 0x20000100. The one write is the "update" flag when you quit, as the official firmware's `M997`. The pause menu's choices go over a restart in the game's own RAM: from the window to the end of the SRAM, and the depth window in the CCM. | `platform/xbuddy/xbuddy.ld` `MEMORY`, `board.c` `board_reboot_to_bootloader()`, `port/xb_game.c` `restart()` | `grep -rn "DX_FW_UPDATE_FLAG" $D`; boot test with `--play tools/printer/time_limit.txt --finish clock --restarts 2 --frame-ms 200 --frames 700` |
| 8 | **No files are written (or read).** The firmwares have no file system. Every file function ends in newlib's `_open()`, which refuses every name: `port/xb_demo.c`, and in the game `port/xb_syscalls.c` (the files there are the emulator's, for loading the race on a PC: only with `carma_builder_flag`, which `tools/emu/run.py` sets and the image has at 0). Network play is a stub (`port/net_null.c`). | `port/xb_demo.c` `_open()`, `port/xb_syscalls.c` | `grep -n "carma_builder_flag" port/xb_syscalls.c`: the first thing in every function; `grep -rn "carma_builder_flag *=" port` finds no assignment but its definition |
| 9 | **Heaters stay off and stepper drivers stay disabled** for the whole session, set as the very first thing after reset, before the clocks (pins: prusa_doomed's SAFETY.md claim 9). The error screen runs `board_safe_state()` again. | `platform/xbuddy/safe_state.c` `board_safe_state()`, `port/xb_demo.c` `error_screen()`, `port/xb_log.c` `xb_error_screen()` | `grep -rnE "TIM3\|GPIOB, (0\|1)\b" $D` finds only the two lines of `board_safe_state()`; `make unit-test` checks exactly these pins, each at its level, and no other (xBuddy, XLBuddy for seven BOM ids); boot test |
| 10 | **Fans (xBuddy): print fan off, hotend fan on while the nozzle is hot**, like the official firmware at idle. On a crash: hotend fan on. | `platform/xbuddy/fans.c` | `make unit-test` |
| 11 | **Nothing else is driven.** Used: SPI6 + DMA2 (display and LED chain), bit-banged I2C3 (touch, read only), TIM2 (speaker, silent so far), ADC1 (nozzle thermistor, read only), OTG_HS (xBuddy's USB-A port, claim 13; the render demo only), the random number generator (the game: a seed), GPIO for the knob and the pins above. BRender and Dethrace touch no peripheral; the port reads SysTick for the time, sets the knob's pull-ups as prusa_duke3d does, and takes the display DMA's interrupt (DMA2 stream 5) to send the next piece of a picture through `lcd.c`'s functions. | `board.c` `board_init()`, `lcd.c`, `touch.c`, `audio.c`, `usb.c` | `grep -rn "RCC->A[HP]B[12]ENR" $D` lists every clock that gets turned on; `grep -rnE "\b(GPIO[A-K]\|RCC\|FLASH\|SPI[0-9]\|I2C[0-9]\|TIM[0-9]+\|DMA[0-9]\w*\|USART[0-9]\|UART[0-9]\|ADC[0-9]?\|PWR\|SCB\|NVIC\|SysTick\|IWDG\|RTC)\s*->" port engine` finds only two SysTick reads in `port/xb_demo.c`, a DMA2 read in `xb_game_io.c`, the fault registers in `xb_log.c` and `xb_boot.c` and the random numbers in `xb_game.c`; `grep -rnE "pin_(setup\|set\|clr\|write)\(" port` finds only the three knob pull-ups, once in each firmware; the boot test lists the peripherals written |
| 12 | **The status LEDs only get colours**, written between frames with the backlight at 100 %. | `platform/xbuddy/leds.c`, `lcd.c` `lcd_write_leds()` | `grep -n "pin_set(SEL_PORT" platform/xbuddy/lcd.c` finds one line; `make unit-test` decodes the bits |
| 13 | **The USB-A port (xBuddy) only powers and reads a mouse or a keyboard.** Host on OTG_HS with its internal PHY (PB14/PB15, AF12); port power PD8 (off at start, on 200 ms after the host is up), its over-current flag PD9 read only: low twice in a row switches the port off for good and stops on the error screen. Only HID boot-protocol mice and keyboards are used (the one write is a keyboard's Num Lock LED); no mass storage driver is built, so a USB stick is never read or written. The XLBuddy image has no USB code. | `platform/xbuddy/usb.c`, `tusb_config.h`, `Makefile` (`USB_SRC`) | `grep -rnE "GPIO(B, 1[45]\|D, [89])\b" $D` finds only `usb.c`; `grep -n "CFG_TUH_MSC\|CFG_TUH_CDC\|CFG_TUH_VENDOR" platform/xbuddy/tusb_config.h` (all 0); `arm-none-eabi-nm build/fw/demo-xl.elf \| grep -c "tuh_\|tusb_"` gives 0 |
| 14 | **XL: the toolheads and the modular bed are never addressed.** No UART is set up, and no pin but the display's, the LEDs', the touch controller's, the buzzer's and those of the safe state becomes an output (RS485, toolhead resets, USB power, external flash and ESP stay as the reset left them). | (no code) | `grep -rnE "USART\|UART" $D` finds nothing; `tools/printer/boot_test.py --xl BOM` fails on any other pin and on a safe pin at the wrong level (tried with the xBuddy's image: 17 complaints) |
| 15 | **Running out of memory or stack stops on the error screen** (the render demo), never runs on with bad data: BRender's failures (an allocation that fails included) go to `error_screen()` through its diagnostic handler; the free stack is checked every frame (painted CCM) and the demo stops below 512 B. The error screen puts the safe state again and reboots into the bootloader on a click. | `port/xb_demo.c` `br_failure()`, `stack_free()` | read the functions |
| 16 | **The game stops on an error screen too**: a damaged image (each block unpacked into RAM has a checksum), no memory, the engine's own fatal errors and every processor fault end in `xb_error_screen()`: safe state, speaker off, hotend fan on, then only watchdog and knob; a click restarts the printer. One fault is survived: a jump to a function that the image leaves out returns 0 instead (`missing_function()`: only for addresses of the emulator's code, outside the chip's flash). And one call of the engine is skipped: that of a debugger, which a printer does not have (`carma_complaint()`). The pause menu shows how often either happened. | `port/xb_boot.c`, `port/xb_log.c`, `port/xb_dispatch.c` | read the functions; `make boot-test` |
| 17 | **The bootloader is always one reset away.** The game needs no way into it: the reset button by the display restarts the printer, and the bootloader, which runs at every start, offers any `.bbf` on the USB stick. The watchdog restarts a firmware that hangs. | `platform/xbuddy/board.c` | - |

## Getting back to the official firmware

Nothing above changes the bootloader, so the normal Prusa procedure always works: put the
official `.bbf` on a USB stick, press the reset button by the display and flash it. (The render
demo also reboots straight into the bootloader's update mode when the knob is held for 10 s; in the
game the held knob is the handbrake and, after 4 s, the menu.)

The one permanent change is not made by this firmware: the bootloader only accepts
unsigned firmware after the "appendix" on the board has been broken off, which voids the
warranty.

## Not trusting the binary

Build it yourself: `make bbf` (the render demo), `make snapshot-check game-bbf` (the game). Two
builds from the same commit and toolchain (arm-none-eabi-gcc 13.2.1 from Ubuntu 24.04, Python 3) in
the same folder give byte-identical `.bbf` files. (Checked for the render demo 0.0.2 to 0.0.7 and
the game 0.0.13. In a folder with a longer name the game 0.0.14 differs in one word, a pointer left
on the stack, and in the checksums over it; on another disk the race's data may lie in another
order: HANDOFF.md.) No game data goes into the render demo; the game's image holds the race's data
from the freeware demo.

Trusting a stranger's binary is like accepting an open škopek from a bloke behind the main station: usually
only beer, occasionally you wake up without a kidney.

## Tests

| Command | What it runs |
|---|---|
| `make unit-test` | the board logic and the safe state of both boards on a PC (unchanged sources); the script parser; BRender's token table against upstream |
| `make render-test`, `make qemu-render-test`, `make m4-render-test` | BRender's scenes on the PC, as 32-bit ARM code and built as the firmware under qemu-arm: the same pictures, CRC for CRC (`tools/render_test/golden.txt`) |
| `make demo-test` | the render demo's scene on the PC with the printer's heap |
| `make snapshot-check` | the game's race on an emulated CPU with everything read-only that the printer keeps in flash: no write there, the same pictures |
| `make boot-test` | the game's finished image on an emulated board: boots, drives, brakes, pause menu; the checks above. With `BOOT_ARGS` also a race won in each of the three ways, every power-up, water, long races |

What a PC cannot test: the display, touch, speaker, LED and USB hardware, the bootloader
hand-over and the frame rate (the demo's purpose).

Those parts get tested the traditional way: a human presses the button while clenching his arse.
