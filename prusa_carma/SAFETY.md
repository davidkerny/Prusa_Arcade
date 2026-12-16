# Safety and review guide

A replacement firmware for a 3D printer controls heaters, motors and memories that hold the
printer's settings. This page lists what could go wrong, what this firmware does about it,
**where in the code that happens**, and how to check it yourself. Paths are relative to this
folder.

**State 0.0.7: the only firmware is the render demo** (`make bbf` ->
`build/prusa_carma-<printer>-0.0.7-renderdemo.bbf` and `...-renderdemo-x87double.bbf`, the same
code but BRender's x87 emulation, `-DCARMA_X87_DOUBLE`): BRender draws synthetic scenes, no
game, no game data, no files. `make bbf` packs the xBuddy image only (MK4, MK3.5, CORE One,
CORE One L); the XLBuddy image is not released for now (`make bbf-xl` builds it, the claims
below cover it too). The board code (`platform/xbuddy/`) is prusa_duke3d's (prusa_wolf3d's,
prusa_doomed's), copied unchanged except the linker script (no data header; this demo's
memory split), so the claims are theirs, checked again here.

**What the firmware compiles:** `platform/xbuddy/*.c` (board), `port/xb_demo.c`,
`port/xb_controls.c`, `port/demo_scene.c`, `port/mem_track.c`, `port/br_host_null.c`, BRender
(`engine/brender/`, the files `BR_SRC` in the Makefile lists), `third_party/tinyusb/src` (USB
host, xBuddy image only). Not in the firmware yet: Dethrace (`engine/dethrace/`), the PC test
(`port/host_main.c`, `plat_host.c`, `os_host.c`, `script.c`), the ARM probe
(`port/arm_probe.c`). The greps below cover all of `platform`, `port`, `engine/brender` and
TinyUSB:

```bash
D="platform port engine/brender third_party/tinyusb/src"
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
| 3 | **Internal flash is never erased or programmed.** The only flash register written is `FLASH->ACR` (wait states); without `FLASH->KEYR` the flash controller stays locked. | `platform/xbuddy/board.c` `clock_init()` | `grep -rnE "FLASH->" $D` finds only `FLASH->ACR` |
| 4 | **OTP is only read** (the board's BOM id). | `platform/xbuddy/otp.c` | read the function: `const volatile` reads only |
| 5 | **GT911 configuration is never written.** The only register written is the status register 0x814E (acknowledges a touch report). | `platform/xbuddy/touch.c` `touch_write_reg()` | `grep -n "touch_write_reg\|GT911_REG_STATUS" platform/xbuddy/touch.c` |
| 6 | **Backup SRAM is never touched.** | `platform/xbuddy/xbuddy.ld`, `board.c` | `grep -rnE "BKPSRAM\|BDRST\|0x40024000" $D` finds only a comment |
| 7 | **The bootloader's shared RAM (DXRAM, 0x20000000-0x200000FF) is not used for data.** The linker's RAM starts at 0x20000100. The one write is the "update" flag when you quit, as the official firmware's `M997`. | `platform/xbuddy/xbuddy.ld` `MEMORY`, `board.c` `board_reboot_to_bootloader()` | `grep -rn "DX_FW_UPDATE_FLAG" $D` |
| 8 | **No files are written (or read).** The firmware has no file system. BRender's file functions go through newlib's `fopen()`, whose `_open()` (`port/xb_demo.c`) refuses every name; the demo opens none. | `port/xb_demo.c` `_open()` | `grep -rn "_open\|fopen" port/xb_demo.c port/demo_scene.c port/xb_controls.c` |
| 9 | **Heaters stay off and stepper drivers stay disabled** for the whole session, set as the very first thing after reset, before the clocks (pins: prusa_doomed's SAFETY.md claim 9). The error screen runs `board_safe_state()` again. | `platform/xbuddy/safe_state.c` `board_safe_state()`, `port/xb_demo.c` `error_screen()` | `grep -rnE "TIM3\|GPIOB, (0\|1)\b" $D` finds only the two lines of `board_safe_state()`; `make unit-test` checks exactly these pins, each at its level, and no other (xBuddy, XLBuddy for seven BOM ids) |
| 10 | **Fans (xBuddy): print fan off, hotend fan on while the nozzle is hot**, like the official firmware at idle. On a crash: hotend fan on. | `platform/xbuddy/fans.c` | `make unit-test` |
| 11 | **Nothing else is driven.** Used: SPI6 + DMA2 (display and LED chain), bit-banged I2C3 (touch, read only), TIM2 (speaker, silent in this demo), ADC1 (nozzle thermistor, read only), OTG_HS (xBuddy's USB-A port, claim 13), GPIO for the knob and the pins above. BRender and the demo touch no peripheral; the demo reads SysTick for the time and sets the knob's pull-ups as prusa_duke3d does. | `board.c` `board_init()`, `lcd.c`, `touch.c`, `audio.c`, `usb.c` | `grep -rn "RCC->A[HP]B[12]ENR" $D` lists every clock that gets turned on; `grep -rnE "\b(GPIO[A-K]\|RCC\|FLASH\|SPI[0-9]\|I2C[0-9]\|TIM[0-9]+\|DMA[0-9]\w*\|USART[0-9]\|UART[0-9]\|ADC[0-9]?\|PWR\|SCB\|NVIC\|SysTick\|IWDG\|RTC)\s*->" port engine/brender` finds only two SysTick reads in `port/xb_demo.c`; `grep -rnE "pin_(setup\|set\|clr\|write)\(" port` finds only the three knob pull-ups |
| 12 | **The status LEDs only get colours**, written between frames with the backlight at 100 %. | `platform/xbuddy/leds.c`, `lcd.c` `lcd_write_leds()` | `grep -n "pin_set(SEL_PORT" platform/xbuddy/lcd.c` finds one line; `make unit-test` decodes the bits |
| 13 | **The USB-A port (xBuddy) only powers and reads a mouse or a keyboard.** Host on OTG_HS with its internal PHY (PB14/PB15, AF12); port power PD8 (off at start, on 200 ms after the host is up), its over-current flag PD9 read only: low twice in a row switches the port off for good and stops on the error screen. Only HID boot-protocol mice and keyboards are used (the one write is a keyboard's Num Lock LED); no mass storage driver is built, so a USB stick is never read or written. The XLBuddy image has no USB code. | `platform/xbuddy/usb.c`, `tusb_config.h`, `Makefile` (`USB_SRC`) | `grep -rnE "GPIO(B, 1[45]\|D, [89])\b" $D` finds only `usb.c`; `grep -n "CFG_TUH_MSC\|CFG_TUH_CDC\|CFG_TUH_VENDOR" platform/xbuddy/tusb_config.h` (all 0); `arm-none-eabi-nm build/fw/demo-xl.elf \| grep -c "tuh_\|tusb_"` gives 0 |
| 14 | **XL: the toolheads and the modular bed are never addressed.** No UART is set up. | (no code) | `grep -rnE "USART\|UART" $D` finds nothing |
| 15 | **Running out of memory or stack stops on the error screen**, never runs on with bad data: BRender's failures (an allocation that fails included) go to `error_screen()` through its diagnostic handler; the free stack is checked every frame (painted CCM) and the demo stops below 512 B. The error screen puts the safe state again and reboots into the bootloader on a click. | `port/xb_demo.c` `br_failure()`, `stack_free()` | read the functions |

## Getting back to the official firmware

Nothing above changes the bootloader, so the normal Prusa procedure always works: put the
official `.bbf` on a USB stick and flash it. Holding the knob for 10 s reboots straight into
the bootloader's update mode.

The one permanent change is not made by this firmware: the bootloader only accepts
unsigned firmware after the "appendix" on the board has been broken off, which voids the
warranty.

## Not trusting the binary

Build it yourself: `make bbf`. Two builds from the same commit and toolchain
(arm-none-eabi-gcc 13.2.1 from Ubuntu 24.04, Python 3) give byte-identical `.bbf` files
(checked for 0.0.2 to 0.0.7, both variants). No game data goes in.

## Tests

| Command | What it runs |
|---|---|
| `make unit-test` | the board logic and the safe state of both boards on a PC (unchanged sources); the script parser; BRender's token table against upstream |
| `make render-test`, `make qemu-render-test`, `make m4-render-test` | BRender's scenes on the PC, as 32-bit ARM code and built as the firmware under qemu-arm: the same pictures, CRC for CRC (`tools/render_test/golden.txt`) |
| `make demo-test` | the render demo's scene on the PC with the printer's heap |

What a PC cannot test: the display, touch, speaker, LED and USB hardware, the bootloader
hand-over and the frame rate (the demo's purpose).

## When the game comes

Before the first game `.bbf`, this page gets the game's own claims: the engine's file
writes (Dethrace writes through `DRfopen()` -> `OS_fopen()`: options, `KEYMAP_X.TXT` (a failed
open is a FatalError there), save games, replays, numbered dumps in `utility.c`; and with plain
`fopen()` in three places: `errors.c` DIAGNOST.TXT with diagnostics on, `opponent.c` path
editing, `racestrt.c` a cheat writing `PROG.ACT`) must all end in nothing; network play
stays out (`port/net_null.c`); the greps then cover `engine/dethrace` too. The PC test's
`OS_fopen()` (`port/os_host.c`) already refuses and logs writes.
