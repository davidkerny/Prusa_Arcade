/* USB mouse and keyboard reports from platform/xbuddy/usb.c (prusa_duke3d's interface). */
#ifndef CONTROLS_H
#define CONTROLS_H

#include <stdbool.h>
#include <stdint.h>

void controls_mouse(uint8_t buttons, int dx, int dy, int wheel);
void controls_mouse_gone(void);
void controls_keyboard(uint8_t modifiers, const uint8_t keys[6]);
void controls_keyboard_gone(void);

/* The render demo: true while the USB keyboard holds this HID usage code. */
bool controls_key_held(uint8_t usage);

#endif
