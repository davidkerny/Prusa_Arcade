// TinyUSB configuration: host only, on OTG_HS with its internal full-speed PHY (PB14/PB15, the
// xBuddy's USB-A port). Mice and keyboards: up to 3 devices, one hub (a keyboard and a mouse
// through a hub, a combo receiver), 4 HID interfaces. ZX_Spectrum_Emulator's config without
// mass storage and with fewer devices: 2 KB of RAM.
#pragma once

#define CFG_TUSB_MCU          OPT_MCU_STM32F4
#define CFG_TUSB_OS           OPT_OS_NONE
#define CFG_TUSB_DEBUG        0

#define CFG_TUH_ENABLED       1
#define BOARD_TUH_RHPORT      1 // OTG_HS
#define CFG_TUH_MAX_SPEED     OPT_MODE_FULL_SPEED
#define CFG_TUH_DWC2_DMA_ENABLE 0 // slave mode: buffers may live anywhere

#define CFG_TUH_ENUMERATION_BUFSIZE 256 // also holds a HID report descriptor
#define CFG_TUH_TASK_QUEUE_SZ 8
#define CFG_TUH_HUB           1
#define CFG_TUH_DEVICE_MAX    3 // not counting the hub
#define CFG_TUH_MSC           0
#define CFG_TUH_HID           4
#define CFG_TUH_HID_EPIN_BUFSIZE  64
#define CFG_TUH_HID_EPOUT_BUFSIZE 8
#define CFG_TUH_CDC           0
#define CFG_TUH_VENDOR        0
