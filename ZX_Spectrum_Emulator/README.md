# ZX Spectrum for Prusa MK4

A ZX Spectrum 48K/128K emulator that runs as firmware on the Prusa MK4 (xBuddy board).
Games load from a USB flash drive (`.tap .tzx .z80 .sna`).
You play with the printer's knob, the touch screen, or a USB keyboard, mouse or HID gamepad through a hub.
The platform layer comes from the DOOM-for-MK4 project.

Full documentation (Czech): **[README.cs.md](README.cs.md)**. Safety rules: [SAFETY.md](SAFETY.md).

> **0.1.6 runs on the printers:** USB drive, hub, keyboard and mouse work. Most Spectrum games confirm with a number, `0`, Space or fire, not Enter. Test notes: [README.cs.md](README.cs.md#stav-testování).

| Step | |
|---|---|
| 1 | Copy `release/usb-starter/ZX/` (ROMs + a test tape) to a FAT32/exFAT drive; put games anywhere under `ZX/` |
| 2 | Put `release/zx-mk4-0.1.6.bbf` in the drive's root; flash it from the bootloader (the printer needs the broken-off appendix for unsigned firmware) |
| 3 | Knob: turn = joystick, click = fire, hold 1.2 s = menu. Touch: left half = direction, right half = fire, top corners = menu / on-screen keyboard |
| 4 | Back to printing: Menu → Konec reboots into the bootloader; flash the official `.bbf` (printer settings are kept) |

| Build | |
|---|---|
| `make` | firmware `.elf/.bin` and `.bbf` for MK4, MK3.5, Core One, Core One L |
| `make host` | PC runner `build/zxhost` (headless, PPM screenshots, scripted UI) |
| `make test` | host tests |

License: GPL-3.0. Third-party: z80emu (free), TinyUSB (MIT), FatFs (BSD-like), CMSIS (Apache-2.0). Spectrum ROMs © Amstrad, which allows distributing them with emulators.
