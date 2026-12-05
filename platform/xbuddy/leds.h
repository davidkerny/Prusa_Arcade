// Status LEDs under the display (xLCD): they flash red when the player is hit.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LEDS_DRIVERS 4 // three RGB LEDs, then the display backlight (green channel)

// LEDs off, backlight at 100 %: what the official firmware sends when it starts.
void leds_init(void);

// Call after a display frame (the SPI is free then) with Doom's damage counter
// (player.damagecount, 0 outside a level): sets the red, writes only after a change.
void leds_damage(int damagecount);

// Red for a damage counter: 0 = off, a hit flashes clearly, a big hit at full red.
uint8_t leds_damage_red(int damagecount);

// The SPI bytes for the chain (green, red, blue per driver, as Prusa's neopixel.hpp at
// 10.5 MHz), including the low tail that latches the colours; returns the length.
#define LEDS_BUF_SIZE ((LEDS_DRIVERS * 24 * 13 + 536 + 7) / 8)
unsigned leds_encode(uint8_t out[LEDS_BUF_SIZE], const uint8_t rgb[LEDS_DRIVERS][3]);
