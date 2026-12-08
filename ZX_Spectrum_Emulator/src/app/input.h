// All input devices -> Spectrum keyboard / joystick / mouse, and UI events for the menus.
//
// Sources: USB keyboard (HID boot report), USB mouse, USB gamepad (HID, parsed by
// hidpad.c), the printer's knob and button, the touch screen (virtual joystick and
// on-screen keyboard).
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Joystick directions as produced by every source
enum { JOY_R = 1, JOY_L = 2, JOY_D = 4, JOY_U = 8, JOY_F = 16 };

typedef enum {
    JM_KEMPSTON,
    JM_SINCLAIR1, // 6 7 8 9 0 (left right down up fire)
    JM_SINCLAIR2, // 1 2 3 4 5
    JM_CURSOR,    // 5 8 6 7 0 (Protek / AGF)
    JM_QAOP,      // Q A O P Space
    JM_COUNT
} joy_mode_t;

typedef enum { KNOB_LEFT_RIGHT, KNOB_UP_DOWN, KNOB_COUNT } knob_mode_t;
typedef enum { MOUSE_KEMPSTON, MOUSE_JOYSTICK, MOUSE_COUNT } mouse_mode_t;

// UI events
typedef enum {
    EV_NONE, EV_UP, EV_DOWN, EV_LEFT, EV_RIGHT, EV_OK, EV_BACK, EV_MENU,
    EV_PGUP, EV_PGDN, EV_TAP, EV_CHAR,
    EV_QSAVE, EV_QLOAD, EV_OSK, // F2, F3, on-screen keyboard toggle
} ev_type_t;

typedef struct {
    uint8_t type;
    char ch;        // EV_CHAR: letter or digit typed on a keyboard (quick jump in lists)
    int16_t x, y;   // EV_TAP
} ui_event_t;

void input_init(void);

// --- sources (called by the platform) ---
void input_kbd_report(uint8_t modifiers, const uint8_t keys[6]);
void input_kbd_gone(void);
void input_mouse(int16_t dx, int16_t dy, int8_t wheel, uint8_t buttons); // buttons: bit0 L, bit1 R, bit2 M
void input_mouse_gone(void);
void input_pad(uint8_t slot, uint8_t joy, uint16_t buttons); // buttons beyond fire: bit0 = 2nd button...
void input_pad_gone(uint8_t slot);
void input_knob(int8_t steps, bool pressed);              // every few ms
void input_touch(uint8_t n, const int16_t *x, const int16_t *y); // n points (0 = released)

// --- game side ---
void input_set_ui_mode(bool menu);   // menus get events, the game gets nothing
void input_build_matrix(void);       // once per emulated frame
void input_set_joy_mode(joy_mode_t m);
void input_set_qwertz(bool on); // Czech/German keyboard: swap Y and Z
bool input_qwertz(void);
joy_mode_t input_joy_mode(void);
const char *input_joy_name(joy_mode_t m);
void input_set_knob_mode(knob_mode_t m);
knob_mode_t input_knob_mode(void);
const char *input_knob_name(knob_mode_t m);
void input_set_mouse_mode(mouse_mode_t m);
mouse_mode_t input_mouse_mode(void);
const char *input_mouse_name(mouse_mode_t m);
bool input_mouse_present(void);
bool input_kbd_present(void);
uint8_t input_pads_present(void);

// on-screen keyboard (touch)
void input_osk_show(bool on);
bool input_osk_visible(void);
bool input_osk_dirty(void);          // needs redrawing
void input_osk_draw(void);
#define OSK_Y 192                    // overlay covers rows OSK_Y..319

// --- UI side ---
bool input_event(ui_event_t *e);
void input_flush_events(void);
