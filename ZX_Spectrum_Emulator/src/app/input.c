// Input devices -> Spectrum and UI. See input.h.
#include "input.h"

#include <string.h>

#include "lcd.h"
#include "video.h"
#include "zx.h"

uint32_t plat_ms(void); // platform clock

// ---------------------------------------------------------------------------
// UI event queue
// ---------------------------------------------------------------------------

#define EVQ 32
static ui_event_t evq[EVQ];
static volatile uint8_t ev_wr, ev_rd;
static bool ui_mode = true;

static void push(uint8_t type) {
    const uint8_t n = (uint8_t)((ev_wr + 1) % EVQ);
    if (n == ev_rd)
        return;
    evq[ev_wr].type = type;
    evq[ev_wr].ch = 0;
    evq[ev_wr].x = evq[ev_wr].y = 0;
    ev_wr = n;
}

static void push_tap(int16_t x, int16_t y) {
    const uint8_t n = (uint8_t)((ev_wr + 1) % EVQ);
    if (n == ev_rd)
        return;
    evq[ev_wr] = (ui_event_t) { .type = EV_TAP, .x = x, .y = y };
    ev_wr = n;
}

static void push_char(char c) {
    const uint8_t n = (uint8_t)((ev_wr + 1) % EVQ);
    if (n == ev_rd)
        return;
    evq[ev_wr] = (ui_event_t) { .type = EV_CHAR, .ch = c };
    ev_wr = n;
}

bool input_event(ui_event_t *e) {
    if (ev_rd == ev_wr)
        return false;
    *e = evq[ev_rd];
    ev_rd = (uint8_t)((ev_rd + 1) % EVQ);
    return true;
}

void input_flush_events(void) { ev_rd = ev_wr; }

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

static joy_mode_t joy_mode = JM_KEMPSTON;
static knob_mode_t knob_mode = KNOB_LEFT_RIGHT;
static mouse_mode_t mouse_mode = MOUSE_KEMPSTON;

static bool qwertz = true;
void input_set_qwertz(bool on) { qwertz = on; }
bool input_qwertz(void) { return qwertz; }

// HID usages are key positions (US layout): on QWERTZ the key labelled Z sends Y and back.
static uint8_t layout_key(uint8_t k) {
    if (qwertz && k == 0x1C) return 0x1D;
    if (qwertz && k == 0x1D) return 0x1C;
    return k;
}

void input_set_joy_mode(joy_mode_t m) { joy_mode = m < JM_COUNT ? m : JM_KEMPSTON; }
joy_mode_t input_joy_mode(void) { return joy_mode; }
const char *input_joy_name(joy_mode_t m) {
    static const char *const n[JM_COUNT] = { "Kempston", "Sinclair 1 (6-0)", "Sinclair 2 (1-5)", "Cursor (5-8,0)", "QAOP+mezera" };
    return m < JM_COUNT ? n[m] : "?";
}
void input_set_knob_mode(knob_mode_t m) { knob_mode = m < KNOB_COUNT ? m : KNOB_LEFT_RIGHT; }
knob_mode_t input_knob_mode(void) { return knob_mode; }
const char *input_knob_name(knob_mode_t m) {
    static const char *const n[KNOB_COUNT] = { "vlevo/vpravo", "nahoru/dolu" };
    return m < KNOB_COUNT ? n[m] : "?";
}
void input_set_mouse_mode(mouse_mode_t m) { mouse_mode = m < MOUSE_COUNT ? m : MOUSE_KEMPSTON; }
mouse_mode_t input_mouse_mode(void) { return mouse_mode; }
const char *input_mouse_name(mouse_mode_t m) {
    static const char *const n[MOUSE_COUNT] = { "Kempston mys", "joystick" };
    return m < MOUSE_COUNT ? n[m] : "?";
}

void input_set_ui_mode(bool menu) {
    ui_mode = menu;
    input_flush_events();
}

// ---------------------------------------------------------------------------
// USB keyboard (HID boot protocol)
// ---------------------------------------------------------------------------

static bool kbd_present;
static uint8_t kbd_mods;
static uint8_t kbd_keys[6];

bool input_kbd_present(void) { return kbd_present; }

typedef struct {
    uint8_t k1, k2;
} chord_t;

#define C1(a) { (a), ZXK_NONE }
#define C2(a, b) { (a), (b) }
#define NO { ZXK_NONE, ZXK_NONE }

// HID usage 0x04.. -> Spectrum, unshifted
static const chord_t hid_plain[0x39] = {
    [0x04] = C1(ZXK_A), C1(ZXK_B), C1(ZXK_C), C1(ZXK_D), C1(ZXK_E), C1(ZXK_F), C1(ZXK_G), C1(ZXK_H),
    C1(ZXK_I), C1(ZXK_J), C1(ZXK_K), C1(ZXK_L), C1(ZXK_M), C1(ZXK_N), C1(ZXK_O), C1(ZXK_P),
    C1(ZXK_Q), C1(ZXK_R), C1(ZXK_S), C1(ZXK_T), C1(ZXK_U), C1(ZXK_V), C1(ZXK_W), C1(ZXK_X),
    C1(ZXK_Y), C1(ZXK_Z),
    [0x1E] = C1(ZXK_1), C1(ZXK_2), C1(ZXK_3), C1(ZXK_4), C1(ZXK_5), C1(ZXK_6), C1(ZXK_7), C1(ZXK_8),
    C1(ZXK_9), C1(ZXK_0),
    [0x28] = C1(ZXK_ENTER),
    [0x2A] = C2(ZXK_CAPS, ZXK_0),   // backspace = DELETE
    [0x2B] = C2(ZXK_CAPS, ZXK_SYM), // tab = extended mode
    [0x2C] = C1(ZXK_SPACE),
    [0x2D] = C2(ZXK_SYM, ZXK_J),    // -
    [0x2E] = C2(ZXK_SYM, ZXK_L),    // =
    [0x33] = C2(ZXK_SYM, ZXK_O),    // ;
    [0x34] = C2(ZXK_SYM, ZXK_7),    // '
    [0x35] = C2(ZXK_SYM, ZXK_X),    // ` -> pound
    [0x36] = C2(ZXK_SYM, ZXK_N),    // ,
    [0x37] = C2(ZXK_SYM, ZXK_M),    // .
    [0x38] = C2(ZXK_SYM, ZXK_V),    // /
};

// with Shift held (US layout symbols); letters keep CAPS SHIFT
static const chord_t hid_shift[0x39] = {
    [0x1E] = C2(ZXK_SYM, ZXK_1), // !
    C2(ZXK_SYM, ZXK_2),          // @
    C2(ZXK_SYM, ZXK_3),          // #
    C2(ZXK_SYM, ZXK_4),          // $
    C2(ZXK_SYM, ZXK_5),          // %
    C2(ZXK_SYM, ZXK_H),          // ^ (arrow up)
    C2(ZXK_SYM, ZXK_6),          // &
    C2(ZXK_SYM, ZXK_B),          // *
    C2(ZXK_SYM, ZXK_8),          // (
    C2(ZXK_SYM, ZXK_9),          // )
    [0x2D] = C2(ZXK_SYM, ZXK_0), // _
    [0x2E] = C2(ZXK_SYM, ZXK_K), // +
    [0x33] = C2(ZXK_SYM, ZXK_Z), // :
    [0x34] = C2(ZXK_SYM, ZXK_P), // "
    [0x36] = C2(ZXK_SYM, ZXK_R), // <
    [0x37] = C2(ZXK_SYM, ZXK_T), // >
    [0x38] = C2(ZXK_SYM, ZXK_C), // ?
};

static bool has_key(const uint8_t keys[6], uint8_t k) {
    for (int i = 0; i < 6; i++)
        if (keys[i] == k)
            return true;
    return false;
}

void input_kbd_report(uint8_t mods, const uint8_t keys[6]) {
    kbd_present = true;
    // new presses -> UI events
    for (int i = 0; i < 6; i++) {
        const uint8_t k = layout_key(keys[i]);
        if (k < 4 || has_key(kbd_keys, keys[i]))
            continue;
        if (ui_mode) {
            switch (k) {
            case 0x52: push(EV_UP); break;
            case 0x51: push(EV_DOWN); break;
            case 0x50: push(EV_LEFT); break;
            case 0x4F: push(EV_RIGHT); break;
            case 0x28: case 0x58: case 0x2C: push(EV_OK); break;
            case 0x29: case 0x2A: case 0x3A: push(EV_BACK); break;
            case 0x4B: push(EV_PGUP); break;
            case 0x4E: push(EV_PGDN); break;
            default:
                if (k >= 0x04 && k <= 0x1D)
                    push_char((char)('a' + k - 0x04));
                else if (k >= 0x1E && k <= 0x27)
                    push_char(k == 0x27 ? '0' : (char)('1' + k - 0x1E));
                break;
            }
        } else {
            switch (k) {
            case 0x29: case 0x3A: push(EV_MENU); break; // Esc, F1
            case 0x3B: push(EV_QSAVE); break;           // F2
            case 0x3C: push(EV_QLOAD); break;           // F3
            case 0x3D: push(EV_OSK); break;             // F4
            default: break;
            }
        }
    }
    kbd_mods = mods;
    memcpy(kbd_keys, keys, 6);
}

void input_kbd_gone(void) {
    kbd_present = false;
    kbd_mods = 0;
    memset(kbd_keys, 0, sizeof kbd_keys);
}

static uint8_t kbd_apply(void) {
    uint8_t joy = 0;
    const bool shift = kbd_mods & 0x22;
    bool used_shift_symbol = false;
    for (int i = 0; i < 6; i++) {
        const uint8_t k = layout_key(kbd_keys[i]);
        // arrows: the joystick, and with a Kempston joystick also the Spectrum's cursor keys
        // (CAPS SHIFT + 5/6/7/8), so menus and games without Kempston react too
        if (k >= 0x4F && k <= 0x52 && joy_mode == JM_KEMPSTON) {
            static const uint8_t cur[4] = { ZXK_8, ZXK_5, ZXK_6, ZXK_7 }; // right, left, down, up
            zx_key(ZXK_CAPS, true);
            zx_key(cur[k - 0x4F], true);
        }
        if (k < 4)
            continue;
        switch (k) {
        case 0x4F: joy |= JOY_R; continue;
        case 0x50: joy |= JOY_L; continue;
        case 0x51: joy |= JOY_D; continue;
        case 0x52: joy |= JOY_U; continue;
        case 0x48: zx_key(ZXK_CAPS, true); zx_key(ZXK_SPACE, true); continue; // Pause = BREAK
        case 0x4C: zx_key(ZXK_CAPS, true); zx_key(ZXK_0, true); continue;     // Delete
        case 0x58: zx_key(ZXK_ENTER, true); continue;                          // keypad Enter
        default: break;
        }
        if (k >= 0x59 && k <= 0x62) { // keypad 1..9, 0
            static const uint8_t kp[10] = { ZXK_1, ZXK_2, ZXK_3, ZXK_4, ZXK_5, ZXK_6, ZXK_7, ZXK_8, ZXK_9, ZXK_0 };
            zx_key(kp[k - 0x59], true);
            continue;
        }
        if (k >= 0x39)
            continue;
        if (shift && hid_shift[k].k1 != 0 && hid_shift[k].k1 != ZXK_NONE) {
            zx_key(hid_shift[k].k1, true);
            zx_key(hid_shift[k].k2, true);
            used_shift_symbol = true;
            continue;
        }
        const chord_t c = hid_plain[k];
        if (c.k1 == 0 && c.k2 == 0)
            continue; // unmapped (an all-zero entry; no real chord is CAPS + CAPS)
        zx_key(c.k1, true);
        zx_key(c.k2, true);
    }
    if (shift && !used_shift_symbol)
        zx_key(ZXK_CAPS, true);
    if (kbd_mods & 0x05) // left Ctrl / left Alt
        zx_key(ZXK_SYM, true);
    if (kbd_mods & 0x50) // right Ctrl / right Alt = fire
        joy |= JOY_F;
    return joy;
}

// ---------------------------------------------------------------------------
// Mouse
// ---------------------------------------------------------------------------

static bool mouse_present;
static uint8_t mouse_buttons;
static int16_t mouse_ui_acc;
static int16_t mjoy_x, mjoy_y; // mouse-as-joystick: recent motion, decays

bool input_mouse_present(void) { return mouse_present; }

void input_mouse(int16_t dx, int16_t dy, int8_t wheel, uint8_t buttons) {
    mouse_present = true;
    const uint8_t pressed = (uint8_t)(buttons & ~mouse_buttons);
    mouse_buttons = buttons;
    if (ui_mode) {
        if (wheel > 0) push(EV_UP);
        if (wheel < 0) push(EV_DOWN);
        mouse_ui_acc = (int16_t)(mouse_ui_acc + dy);
        while (mouse_ui_acc > 24) { push(EV_DOWN); mouse_ui_acc -= 24; }
        while (mouse_ui_acc < -24) { push(EV_UP); mouse_ui_acc += 24; }
        if (pressed & 1) push(EV_OK);
        if (pressed & 2) push(EV_BACK);
        return;
    }
    if (pressed & 4)
        push(EV_MENU); // middle button
    // Kempston mouse: X grows to the right, Y grows upwards (8-bit wrapping counters)
    zx.mouse_x = (uint8_t)(zx.mouse_x + dx);
    zx.mouse_y = (uint8_t)(zx.mouse_y - dy);
    mjoy_x = (int16_t)(mjoy_x + dx);
    mjoy_y = (int16_t)(mjoy_y + dy);
    if (mjoy_x > 60) mjoy_x = 60;
    if (mjoy_x < -60) mjoy_x = -60;
    if (mjoy_y > 60) mjoy_y = 60;
    if (mjoy_y < -60) mjoy_y = -60;
}

void input_mouse_gone(void) {
    mouse_present = false;
    mouse_buttons = 0;
}

static uint8_t mouse_apply(void) {
    zx.mouse_on = mouse_present && mouse_mode == MOUSE_KEMPSTON;
    // Kempston mouse buttons: bit0 right, bit1 left, bit2 middle, active low
    zx.mouse_buttons = (uint8_t)(0xFF & ~(((mouse_buttons & 2) ? 1 : 0) | ((mouse_buttons & 1) ? 2 : 0) | ((mouse_buttons & 4) ? 4 : 0)));
    if (!mouse_present || mouse_mode != MOUSE_JOYSTICK)
        return 0;
    uint8_t joy = 0;
    if (mjoy_x > 6) joy |= JOY_R;
    if (mjoy_x < -6) joy |= JOY_L;
    if (mjoy_y > 6) joy |= JOY_D;
    if (mjoy_y < -6) joy |= JOY_U;
    if (mouse_buttons & 1) joy |= JOY_F;
    // decay towards 0 every frame: stop moving the mouse = stop the joystick
    mjoy_x = (int16_t)(mjoy_x * 3 / 4);
    mjoy_y = (int16_t)(mjoy_y * 3 / 4);
    return joy;
}

// ---------------------------------------------------------------------------
// Gamepads
// ---------------------------------------------------------------------------

#define PADS 2
static uint8_t pad_joy[PADS];
static uint16_t pad_btn[PADS];
static uint8_t pad_on;

uint8_t input_pads_present(void) {
    uint8_t n = 0;
    for (int i = 0; i < PADS; i++)
        n += (pad_on >> i) & 1;
    return n;
}

void input_pad(uint8_t slot, uint8_t joy, uint16_t buttons) {
    if (slot >= PADS)
        return;
    const uint8_t prev = pad_joy[slot];
    const uint16_t prevb = pad_btn[slot];
    pad_on |= (uint8_t)(1u << slot);
    pad_joy[slot] = joy;
    pad_btn[slot] = buttons;
    const uint8_t jp = (uint8_t)(joy & ~prev);
    const uint16_t bp = (uint16_t)(buttons & ~prevb);
    if (ui_mode) {
        if (jp & JOY_U) push(EV_UP);
        if (jp & JOY_D) push(EV_DOWN);
        if (jp & JOY_L) push(EV_LEFT);
        if (jp & JOY_R) push(EV_RIGHT);
        if (jp & JOY_F) push(EV_OK);
        if (bp & 0x0001) push(EV_BACK);       // 2nd button
        if (bp & 0x0FF0) push(EV_BACK);       // select / start
    } else {
        if (bp & 0x0FC0) push(EV_MENU);       // select / start / extra buttons
    }
}

void input_pad_gone(uint8_t slot) {
    if (slot >= PADS)
        return;
    pad_on &= (uint8_t)~(1u << slot);
    pad_joy[slot] = 0;
    pad_btn[slot] = 0;
}

static uint8_t pads_apply(void) {
    uint8_t j = 0;
    for (int i = 0; i < PADS; i++) {
        j |= pad_joy[i];
        if (pad_btn[i] & 0x000F) // buttons 2..5 also fire
            j |= JOY_F;
    }
    return j;
}

// ---------------------------------------------------------------------------
// Knob
// ---------------------------------------------------------------------------

#define KNOB_PULSE_FRAMES 4
#define KNOB_LONG_MS 1200

static int16_t knob_pending;   // steps not yet turned into joystick pulses
static uint8_t knob_pulse;     // frames left of the current pulse
static int8_t knob_dir;
static bool knob_down;
static uint32_t knob_down_ms;
static bool knob_long_done;

void input_knob(int8_t steps, bool pressed) {
    const uint32_t now = plat_ms();
    if (steps) {
        if (ui_mode) {
            for (int i = 0; i < steps; i++) push(EV_DOWN);
            for (int i = 0; i > steps; i--) push(EV_UP);
        } else {
            knob_pending = (int16_t)(knob_pending + steps);
            if (knob_pending > 8) knob_pending = 8;
            if (knob_pending < -8) knob_pending = -8;
        }
    }
    if (pressed && !knob_down) {
        knob_down = true;
        knob_down_ms = now;
        knob_long_done = false;
    } else if (pressed && knob_down && !knob_long_done && now - knob_down_ms >= KNOB_LONG_MS) {
        knob_long_done = true;
        push(ui_mode ? EV_BACK : EV_MENU);
    } else if (!pressed && knob_down) {
        knob_down = false;
        if (!knob_long_done && ui_mode)
            push(EV_OK);
    }
}

static uint8_t knob_apply(void) {
    uint8_t j = 0;
    if (!knob_pulse && knob_pending) {
        knob_dir = knob_pending > 0 ? 1 : -1;
        knob_pending = (int16_t)(knob_pending - knob_dir);
        knob_pulse = KNOB_PULSE_FRAMES;
    }
    if (knob_pulse) {
        knob_pulse--;
        if (knob_mode == KNOB_LEFT_RIGHT)
            j |= knob_dir > 0 ? JOY_R : JOY_L;
        else
            j |= knob_dir > 0 ? JOY_D : JOY_U;
    }
    if (knob_down && !knob_long_done)
        j |= JOY_F;
    return j;
}

// ---------------------------------------------------------------------------
// Touch: virtual joystick, corners, on-screen keyboard
// ---------------------------------------------------------------------------

#define CORNER 56
#define DEAD 18

static bool osk_on, osk_redraw;
static uint8_t osk_latch;        // bit0 CAPS, bit1 SYM latched
static int8_t osk_pressed = -1;  // key index under the finger
static uint8_t touch_joy;

static bool t_down;
static int16_t t_x0, t_y0, t_x, t_y;
static uint32_t t_ms;
static bool t_corner_consumed;

static const uint8_t osk_keys[40] = {
    ZXK_1, ZXK_2, ZXK_3, ZXK_4, ZXK_5, ZXK_6, ZXK_7, ZXK_8, ZXK_9, ZXK_0,
    ZXK_Q, ZXK_W, ZXK_E, ZXK_R, ZXK_T, ZXK_Y, ZXK_U, ZXK_I, ZXK_O, ZXK_P,
    ZXK_A, ZXK_S, ZXK_D, ZXK_F, ZXK_G, ZXK_H, ZXK_J, ZXK_K, ZXK_L, ZXK_ENTER,
    ZXK_CAPS, ZXK_Z, ZXK_X, ZXK_C, ZXK_V, ZXK_B, ZXK_N, ZXK_M, ZXK_SYM, ZXK_SPACE,
};
static const char *const osk_labels[40] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "ENT",
    "CS", "Z", "X", "C", "V", "B", "N", "M", "SS", "SPC",
};

#define OSK_KW 48
#define OSK_KH 32

void input_osk_show(bool on) {
    if (on == osk_on)
        return;
    osk_on = on;
    osk_latch = 0;
    osk_pressed = -1;
    osk_redraw = on;
    video_set_clip(on ? OSK_Y : VID_H);
}

bool input_osk_visible(void) { return osk_on; }
bool input_osk_dirty(void) { return osk_on && osk_redraw; }

void input_osk_draw(void) {
    osk_redraw = false;
    for (int i = 0; i < 40; i++) {
        const int col = i % 10, row = i / 10;
        const uint16_t x = (uint16_t)(col * OSK_KW), y = (uint16_t)(OSK_Y + row * OSK_KH);
        bool lit = i == osk_pressed;
        if (osk_keys[i] == ZXK_CAPS && (osk_latch & 1)) lit = true;
        if (osk_keys[i] == ZXK_SYM && (osk_latch & 2)) lit = true;
        const uint32_t bg = lit ? 0xD0D000 : 0x202020;
        const uint32_t fg = lit ? 0x000000 : 0xFFFFFF;
        lcd_fill(x, y, OSK_KW, OSK_KH, 0x606060);
        lcd_fill((uint16_t)(x + 1), (uint16_t)(y + 1), OSK_KW - 2, OSK_KH - 2, bg);
        const char *l = osk_labels[i];
        const uint16_t w = (uint16_t)(strlen(l) * 12);
        lcd_text((uint16_t)(x + (OSK_KW - w) / 2), (uint16_t)(y + 8), l, fg, bg, 2);
    }
}

static int osk_hit(int16_t x, int16_t y) {
    if (y < OSK_Y || y >= VID_H || x < 0 || x >= VID_W)
        return -1;
    return ((y - OSK_Y) / OSK_KH) * 10 + x / OSK_KW;
}

void input_touch(uint8_t n, const int16_t *xs, const int16_t *ys) {
    const uint32_t now = plat_ms();
    if (n == 0) {
        if (t_down) {
            t_down = false;
            const bool tap = (now - t_ms) < 400 && t_x - t_x0 < 20 && t_x0 - t_x < 20 && t_y - t_y0 < 20 && t_y0 - t_y < 20;
            if (ui_mode) {
                if (tap)
                    push_tap(t_x0, t_y0);
                else if (t_y - t_y0 > 60)
                    push(EV_PGUP); // swipe down = scroll up
                else if (t_y0 - t_y > 60)
                    push(EV_PGDN);
            } else if (!t_corner_consumed && tap) {
                if (t_x0 >= VID_W - CORNER && t_y0 < CORNER)
                    push(EV_MENU);
                else if (t_x0 < CORNER && t_y0 < CORNER)
                    push(EV_OSK);
            }
            if (osk_pressed >= 0) {
                const uint8_t k = osk_keys[osk_pressed];
                if (k == ZXK_CAPS) osk_latch ^= 1;
                else if (k == ZXK_SYM) osk_latch ^= 2;
                else osk_latch = 0;
                osk_pressed = -1;
                osk_redraw = true;
            }
        }
        touch_joy = 0;
        return;
    }

    if (!t_down) {
        t_down = true;
        t_x0 = xs[0];
        t_y0 = ys[0];
        t_ms = now;
        t_corner_consumed = false;
    }
    t_x = xs[0];
    t_y = ys[0];
    if (ui_mode)
        return;

    // on-screen keyboard
    if (osk_on) {
        const int k = osk_hit(xs[0], ys[0]);
        if (k >= 0 || osk_pressed >= 0) {
            if (k != osk_pressed) {
                osk_pressed = (int8_t)k;
                osk_redraw = true;
            }
            touch_joy = 0;
            return;
        }
    }

    // virtual joystick: left half steers relative to where the finger went down,
    // a finger on the right half fires
    uint8_t j = 0;
    const bool corner = (t_x0 < CORNER || t_x0 >= VID_W - CORNER) && t_y0 < CORNER;
    for (int i = 0; i < n && i < 2; i++) {
        const int16_t x = xs[i], y = ys[i];
        if (i == 0 && corner)
            continue; // corners are buttons, not the joystick
        if (x >= VID_W / 2) {
            j |= JOY_F;
        } else if (i == 0) {
            const int dx = x - t_x0, dy = y - t_y0;
            if (dx > DEAD) j |= JOY_R;
            if (dx < -DEAD) j |= JOY_L;
            if (dy > DEAD) j |= JOY_D;
            if (dy < -DEAD) j |= JOY_U;
        } else {
            // second finger on the left half while the first fires: steer from its own start
            // is not tracked; treat it like the first finger's anchor
            const int dx = x - t_x0, dy = y - t_y0;
            if (dx > DEAD) j |= JOY_R;
            if (dx < -DEAD) j |= JOY_L;
            if (dy > DEAD) j |= JOY_D;
            if (dy < -DEAD) j |= JOY_U;
        }
    }
    if (corner && n == 1)
        j = 0;
    touch_joy = j;
}

static void osk_apply(void) {
    if (!osk_on)
        return;
    if (osk_latch & 1) zx_key(ZXK_CAPS, true);
    if (osk_latch & 2) zx_key(ZXK_SYM, true);
    if (osk_pressed >= 0)
        zx_key(osk_keys[osk_pressed], true);
}

// ---------------------------------------------------------------------------
// Joystick emulation
// ---------------------------------------------------------------------------

static void joy_apply(uint8_t j) {
    // opposite directions cancel
    if ((j & (JOY_L | JOY_R)) == (JOY_L | JOY_R)) j &= (uint8_t)~(JOY_L | JOY_R);
    if ((j & (JOY_U | JOY_D)) == (JOY_U | JOY_D)) j &= (uint8_t)~(JOY_U | JOY_D);
    zx.kempston = 0;
    zx.kempston_on = true;
    static const uint8_t map[JM_COUNT][5] = {
        // right, left, down, up, fire
        [JM_SINCLAIR1] = { ZXK_7, ZXK_6, ZXK_8, ZXK_9, ZXK_0 },
        [JM_SINCLAIR2] = { ZXK_2, ZXK_1, ZXK_3, ZXK_4, ZXK_5 },
        [JM_CURSOR]    = { ZXK_8, ZXK_5, ZXK_6, ZXK_7, ZXK_0 },
        [JM_QAOP]      = { ZXK_P, ZXK_O, ZXK_A, ZXK_Q, ZXK_SPACE },
    };
    if (joy_mode == JM_KEMPSTON) {
        zx.kempston = j & 0x1F; // same bit order as KEMP_*
        return;
    }
    for (int b = 0; b < 5; b++)
        if (j & (1u << b))
            zx_key(map[joy_mode][b], true);
}

void input_init(void) {
    ev_wr = ev_rd = 0;
}

void input_build_matrix(void) {
    zx_keys_clear();
    uint8_t j = 0;
    j |= kbd_apply();
    j |= mouse_apply();
    j |= pads_apply();
    j |= knob_apply();
    j |= touch_joy;
    osk_apply();
    joy_apply(j);
}
