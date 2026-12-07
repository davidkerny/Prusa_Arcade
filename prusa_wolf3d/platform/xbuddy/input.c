// Jog knob + touch -> Doom input. See input.h for the control scheme.
#include "input.h"

#include "board.h"
#include "i_xbuddy.h"
#include "touch.h"

// Knob: EN1 = PD13, EN2 = PD12, button = PG3 (active low), all with pull-ups.
// If turning feels reversed, build with CFLAGS_EXTRA=-DENCODER_INVERT=1.
#ifndef ENCODER_INVERT
#define ENCODER_INVERT 0
#endif

// Turning per knob detent: 65536 = 360 degrees. 1092 = 6 degrees.
#ifndef TURN_PER_DETENT
#define TURN_PER_DETENT 1092
#endif

#define HOLD_MS         1000  // in game: menu, in menus: back
#define HOLD_QUIT_MS    10000 // "quit to bootloader?"
#define DOUBLE_CLICK_MS 350

// ---------------------------------------------------------------------------
// 1 ms sampling (SysTick). Everything the game loop needs is latched here, so a
// click shorter than a frame (the game runs at ~10 fps) is never lost.
// ---------------------------------------------------------------------------

static volatile int32_t enc_quarters; // knob position: one detent = 2 quarter steps
static volatile int32_t enc_turn;     // the same, but quick spins count up to 3x
static volatile uint32_t btn_press_seq, btn_release_seq; // debounced edges so far
static volatile uint32_t btn_press_ms, btn_release_ms;   // time of the latest of each

void input_tick_1ms(void) {
    static uint8_t enc_prev, enc_last_raw, btn_cnt;
    static int8_t enc_last_step;
    static uint32_t enc_step_ms;
    static bool btn_raw_prev, btn_state;
    static const int8_t qdec[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };

    const uint32_t now = g_ms;
    const uint8_t raw = (uint8_t)((pin_read(GPIOD, 13) ? 1 : 0) | (pin_read(GPIOD, 12) ? 2 : 0));
    if (raw == enc_last_raw && raw != enc_prev) { // two equal samples in a row
        const int8_t step = qdec[(enc_prev << 2) | raw];
        enc_prev = raw;
        if (step) {
            enc_quarters += step;
            // Acceleration only for steps in the same direction: contact bounce
            // (+1 -1 +1 ...) must cancel out, not drift.
            const uint32_t gap = now - enc_step_ms;
            int32_t mul = 1;
            if (step == enc_last_step) mul = gap < 12 ? 3 : gap < 30 ? 2 : 1;
            enc_turn += step * mul;
            enc_last_step = step;
            enc_step_ms = now;
        }
    }
    enc_last_raw = raw;

    const bool b = !pin_read(GPIOG, 3);
    if (b == btn_raw_prev) {
        if (btn_cnt < 5 && ++btn_cnt == 5 && b != btn_state) { // stable for 5 ms
            btn_state = b;
            if (b) {
                btn_press_ms = now;
                btn_press_seq++;
            } else {
                btn_release_ms = now;
                btn_release_seq++;
            }
        }
    } else {
        btn_cnt = 0;
    }
    btn_raw_prev = b;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

static bool has_touch;
static int32_t enc_consumed, turn_consumed;

// knob button
static uint32_t seen_press, seen_release; // ISR edges already handled
static bool kb_down, kb_hold_done, kb_quit_done;
static uint32_t kb_press_ms, kb_last_click_ms;
static bool auto_walk;
static bool quit_prompt_pending;

// per-tic extras (consumed by I_XBuddyTiccmd)
static int32_t turn_pending;
static uint8_t clicks_pending;   // short clicks: the game fires once or uses for each
static bool weapon_next_pending;

// menu: one key press per step (down for one update, up for the next)
static int menu_steps;
static uint32_t menu_key;
static bool menu_gap;
static uint8_t pend_a, pend_b, pend_start; // queued one-update presses of A / B / START
static uint32_t pulse_last;

// touch
static touch_point_t tpts[2];
static int tcount;
static uint32_t t_last_report;
static bool right_prev, left_prev;

// Test cheat (not on the controls page): the right and left halves tapped by turns, 20
// times each, every tap at most 0.5 s after the one before: god mode on/off, like IDDQD.
#define CHEAT_TAPS   40
#define CHEAT_GAP_MS 500
static int8_t tap_side;   // half of the last tap: 1 = right, -1 = left
static uint8_t tap_count; // taps by turns so far
static uint32_t tap_ms;
static bool god_pending;

void input_init(bool touch) {
    has_touch = touch;
    enc_consumed = enc_quarters;
    turn_consumed = enc_turn;
    // Release count first: a press in between then just reads as "held".
    seen_release = btn_release_seq;
    seen_press = btn_press_seq;
    kb_down = seen_press != seen_release;
    kb_hold_done = true; // a press already in progress does nothing
    kb_quit_done = true;
    kb_press_ms = g_ms;
    clicks_pending = 0;
}

bool input_has_touch(void) { return has_touch; }

bool input_take_quit_prompt(void) {
    const bool q = quit_prompt_pending;
    quit_prompt_pending = false;
    return q;
}

int input_take_detents(void) {
    const int32_t q = enc_quarters;
    int32_t d = (q - enc_consumed) / 2;
    enc_consumed += d * 2;
    if (ENCODER_INVERT) d = -d;
    return (int)d;
}

void I_XBuddyTiccmd(xb_ticcmd_extra_t *x) {
    // Whole turn collected since the last tic; positive angleturn = left in Doom.
    int32_t t = turn_pending;
    turn_pending = 0;
    if (t > 32767) t = 32767;
    if (t < -32768) t = -32768;
    x->angleturn = (short)t;
    x->clicks = clicks_pending;
    clicks_pending = 0;
    x->weapon_next = weapon_next_pending;
    weapon_next_pending = false;
    x->god_mode = god_pending;
    god_pending = false;
}

static void pulse(uint32_t vk) {
    uint8_t *p = vk == VK_A ? &pend_a : vk == VK_B ? &pend_b : &pend_start;
    if (*p < 2) (*p)++; // two clicks inside one frame still count twice
}

// ---------------------------------------------------------------------------
// Knob
// ---------------------------------------------------------------------------

static void knob_turn(bool menu) {
    const int32_t turn_now = enc_turn;
    int32_t dt = turn_now - turn_consumed; // quarter steps, accelerated
    turn_consumed = turn_now;
    const int d = input_take_detents();    // whole detents (menus)
    if (menu) {
        menu_steps += d; // clockwise = down the list
        return;
    }
    if (ENCODER_INVERT) dt = -dt;
    turn_pending -= dt * (TURN_PER_DETENT / 2); // clockwise -> turn right (negative)
}

static void on_press(bool menu, bool attract, uint32_t t) {
    (void)menu;
    kb_press_ms = t;
    kb_hold_done = false;
    kb_quit_done = false;
    if (attract) {
        pulse(VK_START); // title screen / demo: a click opens the menu
        kb_hold_done = true;
    }
}

// A click acts when the knob comes back up, so a long press (menu) never fires.
static void on_release(bool menu, uint32_t t) {
    if (kb_hold_done) return;
    if (menu) {
        pulse(VK_A); // select / confirm
        return;
    }
    if (clicks_pending < 3) clicks_pending++; // fire once, or use (G_BuildTiccmd decides)
    if (!has_touch) {
        if (t - kb_last_click_ms < DOUBLE_CLICK_MS) {
            auto_walk = !auto_walk;
            kb_last_click_ms = t - DOUBLE_CLICK_MS; // a third click starts a new pair
        } else {
            kb_last_click_ms = t;
        }
    }
}

static void knob_button(bool menu, bool attract) {
    // Replay the latched edges in order: press, release, press, ...
    for (;;) {
        if (!kb_down && seen_press != btn_press_seq) {
            seen_press++;
            kb_down = true;
            on_press(menu, attract, btn_press_ms);
        } else if (kb_down && seen_release != btn_release_seq) {
            seen_release++;
            kb_down = false;
            on_release(menu, btn_release_ms);
        } else {
            break;
        }
    }

    if (kb_down) {
        const uint32_t held = g_ms - kb_press_ms;
        if (held >= HOLD_QUIT_MS && !kb_quit_done) {
            kb_quit_done = true;
            quit_prompt_pending = true; // Doom asks; click = yes, hold = no
        } else if (held >= HOLD_MS && !kb_hold_done) {
            kb_hold_done = true;
            auto_walk = false;
            pulse(menu ? VK_B : VK_START); // in menus: back (closes the main menu)
        }
    }
}

// ---------------------------------------------------------------------------
// Touch: left half = walk (top forward, bottom back), right half tap = next weapon
// ---------------------------------------------------------------------------

static void cheat_tap(int8_t side) {
    if (tap_count && side != tap_side && g_ms - tap_ms <= CHEAT_GAP_MS) tap_count++;
    else tap_count = 1;
    tap_side = side;
    tap_ms = g_ms;
    if (tap_count == CHEAT_TAPS) {
        tap_count = 0;
        god_pending = true;
    }
}

static uint32_t touch_keys(bool menu) {
    const int n = touch_poll(tpts, 2);
    if (n >= 0) {
        tcount = n;
        t_last_report = g_ms;
    } else if (tcount && g_ms - t_last_report > 4000) {
        tcount = 0; // backstop against a lost "released" report
    }

    uint32_t keys = 0;
    bool right = false, left = false;
    for (int i = 0; i < tcount; i++) {
        if (tpts[i].x < 240) {
            keys |= tpts[i].y < 160 ? VK_UP : VK_DOWN;
            left = true;
        } else {
            right = true;
        }
    }
    if (right && !right_prev && !menu) {
        weapon_next_pending = true;
        cheat_tap(1);
    }
    if (left && !left_prev && !menu) cheat_tap(-1);
    if (menu) tap_count = 0;
    right_prev = right;
    left_prev = left;

    if (menu) return 0; // menus are driven by the knob
    if ((keys & VK_UP) && (keys & VK_DOWN)) keys = 0;
    return keys;
}

// ---------------------------------------------------------------------------

uint32_t input_update(bool menu, bool attract) {
    if (menu || attract) clicks_pending = 0;
    if (menu) {
        auto_walk = false;
        turn_pending = 0;
    }
    knob_turn(menu);
    knob_button(menu, attract && !menu);

    uint32_t keys = has_touch ? touch_keys(menu) : 0;
    if (auto_walk && !menu) keys |= VK_UP;

    // menu steps as separate presses
    if (menu) {
        if (menu_key) {
            menu_key = 0;
            menu_gap = true;
        } else if (menu_gap) {
            menu_gap = false;
        } else if (menu_steps) {
            menu_key = menu_steps > 0 ? VK_DOWN : VK_UP;
            menu_steps += menu_steps > 0 ? -1 : 1;
        }
        keys |= menu_key;
    } else {
        menu_steps = 0;
        menu_key = 0;
    }

    // A / B / START pulses: down for one update, and the same key never two updates
    // in a row (the game has to see it released in between). A and B only mean
    // "select" / "back" in a menu: once the menu has closed, queued ones are dropped.
    if (!menu) pend_a = pend_b = 0;
    uint32_t pulse_now = 0;
    if (pend_a && !(pulse_last & VK_A)) {
        pulse_now |= VK_A;
        pend_a--;
    }
    if (pend_b && !(pulse_last & VK_B)) {
        pulse_now |= VK_B;
        pend_b--;
    }
    if (pend_start && !(pulse_last & VK_START)) {
        pulse_now |= VK_START;
        pend_start--;
    }
    pulse_last = pulse_now;
    return keys | pulse_now;
}
