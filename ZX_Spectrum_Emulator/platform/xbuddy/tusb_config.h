// TinyUSB configuration: host only, on OTG_HS with its internal full-speed PHY
// (PB14/PB15, the USB-A port of the xBuddy board). Hub, flash drive, keyboard, mouse, pads.
#pragma once

#define CFG_TUSB_MCU          OPT_MCU_STM32F4
#define CFG_TUSB_OS           OPT_OS_NONE
#define CFG_TUSB_DEBUG        2 // log shown on the "insert drive" screen (diagnostics)

#define CFG_TUH_ENABLED       1
#define BOARD_TUH_RHPORT      1 // OTG_HS
#define CFG_TUH_MAX_SPEED     OPT_MODE_FULL_SPEED
#define CFG_TUH_DWC2_DMA_ENABLE 0 // slave mode: buffers may live anywhere

#define CFG_TUH_ENUMERATION_BUFSIZE 256
#define CFG_TUH_HUB           2
#define CFG_TUH_DEVICE_MAX    8
#define CFG_TUH_MSC           1
#define CFG_TUH_MSC_MAXLUN    4
#define CFG_TUH_HID           8 // a keyboard+mouse receiver alone has 2-3 interfaces
#define CFG_TUH_HID_EPIN_BUFSIZE  64
#define CFG_TUH_HID_EPOUT_BUFSIZE 8
#define CFG_TUH_CDC           0
#define CFG_TUH_VENDOR        0
