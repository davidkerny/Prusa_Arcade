#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t x, y; // screen coordinates, 0..479 / 0..319
    uint8_t id;
} touch_point_t;

bool touch_init(void);    // probes the GT911 (read only); false = knob-only mode
bool touch_present(void);
// Returns number of points (0 = released), -2 = no new data, -1 = bus error / no touch.
int touch_poll(touch_point_t *pts, int max_pts);
