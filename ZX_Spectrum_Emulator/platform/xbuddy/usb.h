// USB host (TinyUSB) on the xBuddy USB-A port.
#pragma once

#include <stdbool.h>

void usb_init(void);
void usb_task(void);        // call often (main loop)
bool usb_drive_ready(void); // FatFs volume mounted
const char *usb_info(void); // "disk klav. mys" for the status line
