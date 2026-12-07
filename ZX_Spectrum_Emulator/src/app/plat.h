// What the app needs from the platform (printer or PC test build).
#pragma once

#include <stdbool.h>
#include <stdint.h>

uint32_t plat_ms(void);
void plat_poll(void);          // USB stack, knob, touch -> input_*()
bool plat_drive_ready(void);   // a USB drive is mounted
const char *plat_usb_info(void); // short status, e.g. "USB disk, klavesnice"
void plat_leds(uint8_t r, uint8_t g, uint8_t b); // only called while the display is idle
void plat_quit(void) __attribute__((noreturn)); // reboot into the Prusa bootloader
void plat_log_tail(char *out, unsigned lines, unsigned size); // last lines of the debug log
