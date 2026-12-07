// Generic HID gamepad / joystick: finds X, Y, hat switch and buttons in the report
// descriptor, then turns reports into joystick bits. Platform independent (testable on a PC).
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t bit;    // offset in the report (after the report id byte, if any)
    uint8_t size;    // bits
    int32_t min, max;
    bool present;
} hidpad_field_t;

typedef struct {
    uint8_t report_id;       // 0 = the device uses no report ids
    hidpad_field_t x, y, hat;
    hidpad_field_t button[12];
    uint8_t buttons;
} hidpad_layout_t;

// true if the descriptor describes a joystick or gamepad with at least X/Y or a hat
bool hidpad_parse(const uint8_t *desc, uint16_t len, hidpad_layout_t *out);
// joy = JOY_* bits (fire = first button), buttons = buttons 2..13 as bits 0..11
bool hidpad_decode(const hidpad_layout_t *l, const uint8_t *report, uint16_t len, uint8_t *joy, uint16_t *buttons);
