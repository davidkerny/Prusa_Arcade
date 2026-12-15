/*
 * USB input for the render demo: the last keyboard report (boot protocol: modifiers + up to
 * 6 key codes). The mouse is not used yet. The game's controls (HANDOFF.md, phase F) will
 * replace this file.
 */
#include "controls.h"

#include <string.h>

static uint8_t keys_now[6];

void controls_mouse(uint8_t buttons, int dx, int dy, int wheel) {
    (void)buttons;
    (void)dx;
    (void)dy;
    (void)wheel;
}

void controls_mouse_gone(void) {
}

void controls_keyboard(uint8_t modifiers, const uint8_t keys[6]) {
    (void)modifiers;
    memcpy(keys_now, keys, sizeof(keys_now));
}

void controls_keyboard_gone(void) {
    memset(keys_now, 0, sizeof(keys_now));
}

bool controls_key_held(uint8_t usage) {
    int i;
    for (i = 0; i < 6; i++) {
        if (keys_now[i] == usage) {
            return true;
        }
    }
    return false;
}
