// The printer's knob: quadrature encoder EN1 = PD13, EN2 = PD12, button PG3 (low = pressed).
#pragma once

#include <stdbool.h>
#include <stdint.h>

void knob_init(void);
void knob_tick_1ms(void);              // from SysTick
// Whole detents turned since the last call (+ = clockwise, if KNOB_DIR is right) and
// whether the button is held (debounced).
int8_t knob_take_steps(void);
bool knob_pressed(void);
