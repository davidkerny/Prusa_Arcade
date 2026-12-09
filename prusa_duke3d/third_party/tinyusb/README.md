# TinyUSB (host subset)

USB host stack for the xBuddy's USB-A port (`platform/xbuddy/usb.c`, mouse and keyboard).

| What | Value |
|---|---|
| From | `ZX_Spectrum_Emulator/third_party/tinyusb` on prusa_arcade main (0.1.6, runs on an MK4), byte for byte |
| Upstream | github.com/hathach/tinyusb, see [VERSION.txt](VERSION.txt) |
| Files | host core, hub, HID host, Synopsys DWC2 host driver (`src/`, only what the build uses) |
| Configuration | `platform/xbuddy/tusb_config.h` |
| Licence | MIT, [LICENSE](LICENSE) |
