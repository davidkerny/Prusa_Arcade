// Knob decoding, the same way as in Doom for MK4: sampled every millisecond, a new state
// counts only after two equal samples, one detent = 2 quarter steps, button debounced 5 ms.
#include "knob.h"

#include "board.h"

#ifndef KNOB_DIR
#define KNOB_DIR 1 // -1 flips the direction
#endif

static volatile int32_t quarters; // since boot
static int32_t taken;             // quarters already returned as detents
static volatile bool btn_state;

void knob_init(void) {
    pin_setup(GPIOD, 13, PIN_IN_PU, 0);
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);
}

void knob_tick_1ms(void) {
    static uint8_t prev, last_raw, btn_cnt;
    static bool btn_raw_prev;
    static const int8_t qdec[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };

    const uint8_t raw = (uint8_t)((pin_read(GPIOD, 13) ? 1 : 0) | (pin_read(GPIOD, 12) ? 2 : 0));
    if (raw == last_raw && raw != prev) { // two equal samples in a row
        quarters += qdec[(prev << 2) | raw];
        prev = raw;
    }
    last_raw = raw;

    const bool b = !pin_read(GPIOG, 3);
    if (b == btn_raw_prev) {
        if (btn_cnt < 5 && ++btn_cnt == 5)
            btn_state = b; // stable for 5 ms
    } else {
        btn_cnt = 0;
    }
    btn_raw_prev = b;
}

int8_t knob_take_steps(void) {
    const int32_t q = quarters;
    int32_t d = (q - taken) / 2; // whole detents (rounds toward zero, the rest stays)
    if (d > 100) d = 100;
    if (d < -100) d = -100;
    taken += d * 2;
    return (int8_t)(d * KNOB_DIR);
}

bool knob_pressed(void) { return btn_state; }
