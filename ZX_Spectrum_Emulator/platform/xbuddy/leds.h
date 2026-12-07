// Status LEDs under the display (xLCD): red for a while when the player is hit, the
// middle one yellow while a gun fires.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LEDS_DRIVERS 4 // three RGB LEDs (left, middle, right), then the display backlight

#define LEDS_HOLD_MS 500  // a hit: full red at least this long and while the screen is red,
#define LEDS_FADE_MS 1500 // then fading out over this time

// LEDs off, backlight at 100 %: what the official firmware sends when it starts.
void leds_init(void);

// Call after every display frame (the SPI is free then): the time, whether a level is being
// played, Doom's damage counter (player.damagecount) and whether a gun's muzzle flash lights
// the scene (player.extralight > 0). Writes the LEDs only when their colours change.
void leds_update(uint32_t now_ms, bool in_level, int damagecount, bool muzzle_flash);

// All three off (quitting).
void leds_off(void);
// All three one colour (only written when it changes; the SPI must be free).
void leds_set_rgb(uint8_t r, uint8_t g, uint8_t b);

// The red right after a hit, for the damage counter then: even a small hit is clearly bright.
uint8_t leds_hit_peak(int damagecount);
// The red fading_ms into the fade from peak (0 or less: still the peak).
uint8_t leds_fade(uint8_t peak, int32_t fading_ms);

// The SPI bytes for the chain (green, red, blue per driver, as Prusa's neopixel.hpp at
// 10.5 MHz), including the low tail that latches the colours; returns the length.
#define LEDS_BUF_SIZE ((LEDS_DRIVERS * 24 * 13 + 536 + 7) / 8)
unsigned leds_encode(uint8_t out[LEDS_BUF_SIZE], const uint8_t rgb[LEDS_DRIVERS][3]);
