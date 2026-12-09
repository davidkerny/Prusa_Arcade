// Controls besides the knob and the touch zones (platform/xbuddy/input.c): a USB mouse and a
// USB keyboard (platform/xbuddy/usb.c sends their reports), and the double tap forward on the
// touch screen = a jump forward. Platform independent: the PC host test and the qemu run drive
// it from the script (port/script.c), the printer from update_input() (port/xb_main.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Turning per mouse count, 65536 = 360 degrees: at 800 counts per inch a turn takes 4 inches.
#define CONTROLS_MOUSE_TURN 20

// Boot-protocol reports, any time between two frames.
//   mouse: buttons bit 0 left, 1 right, 2 middle, 3 back, 4 forward (side buttons);
//          dx + = right, dy + = towards the player, wheel + = away from the player
//   keyboard: the modifier bits and 6 HID key codes (0 = none)
void controls_mouse(uint8_t buttons, int dx, int dy, int wheel);
void controls_mouse_gone(void);
void controls_keyboard(uint8_t modifiers, const uint8_t keys[6]);
void controls_keyboard_gone(void);

// Once per frame. keys: the knob's and the touch zones' XK_* (port/duke_port.h; the script's
// in tests); returned with the double tap's, the mouse's and the keyboard's. *turn: + the
// mouse's and the arrow keys' turning (65536 = 360 degrees, + = left). now_ms: any ms clock.
uint16_t controls_frame(uint16_t keys, bool menu, uint32_t now_ms, int32_t *turn);
