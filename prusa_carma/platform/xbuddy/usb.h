// USB host on the xBuddy's USB-A port: a mouse and a keyboard (TinyUSB, usb.c). Their reports
// go to port/controls.c. XLBuddy: stubs (its port has other pins, not used yet).
#pragma once

#include <stdbool.h>
#include <stdint.h>

void usb_init(void);          // once at start; port power on 200 ms later
void usb_task(void);          // often (each frame): TinyUSB's events, the over-current flag
bool usb_over_current(void);  // the port's switch reported over-current: port off for good
uint8_t usb_mice(void);       // mounted mouse interfaces
uint8_t usb_keyboards(void);  // mounted keyboard interfaces
