// USB host (TinyUSB) on the xBuddy USB-A port.
#pragma once

#include <stdbool.h>
#include <stdint.h>

void usb_init(void);
void usb_task(void);        // call often (main loop)
bool usb_drive_ready(void); // FatFs volume mounted
const char *usb_info(void); // diagnostics line
uint32_t usb_irq_count(void);
// a keyboard key changed: HID usage (modifiers 0xE0..0xE7), down 1/0 (from usb_task)
void usb_key_cb(int usage, int down);
