// PC stand-in for platform/xbuddy/touch.h: one finger, put where the test wants it.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint16_t x, y; uint8_t id; } touch_point_t;
extern touch_point_t fake_touch; // where the finger is
extern bool fake_touching;       // false = no finger on the screen
static inline int touch_poll(touch_point_t *pts, int max_pts) {
    if (!fake_touching || max_pts < 1) return 0;
    pts[0] = fake_touch;
    return 1;
}
