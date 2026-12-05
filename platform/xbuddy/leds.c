// Status LEDs under the display (xLCD), red while the player has just been hit.
//
// Facts from Prusa-Firmware-Buddy (led_lcd_cs_selector.cpp, neopixel.hpp, led_manager.cpp,
// led_color.hpp, ProjectOptions.cmake HAS_LEDS = MK4, MK3.5, CORE One, CORE One L, XL):
//   - a chain of four WS2811-type drivers listens to the display's SPI (SPI6 MOSI) while
//     the display's chip select PD11 is high; low selects the display again,
//   - drivers 1-3 are the RGB LEDs, the green channel of driver 4 is the display
//     backlight: the official firmware sets it to 255 (100 %) when it starts,
//   - bits at 10.5 MHz: 1 = 7 high + 6 low SPI bits, 0 = 3 high + 9 low; per driver green,
//     red, blue, MSB first; then at least 51 us low and the drivers show the new colours,
//   - before switching, an ILI9488 NOP leaves MOSI low (a high level at the switch would
//     count as a bit).
// Nothing here is stored anywhere: the drivers forget everything at power off, and the
// bootloader and the official firmware set them again when they start.
#include "leds.h"

#include <string.h>

#include "lcd.h"

// make CFLAGS_EXTRA=-DLEDS=0: never write the LED chain, as the builds before the LEDs (the
// backlight then stays as the bootloader set it).
#ifndef LEDS
#define LEDS 1
#endif

#define T1H 7  // SPI bits high for a 1
#define T1  13 // SPI bits per 1
#define T0H 3  // SPI bits high for a 0
#define T0  12 // SPI bits per 0
#define RESET_BITS 536 // >= 51 us low at 10.5 MHz: latch

static uint8_t buf[LEDS_BUF_SIZE]; // in SRAM, not CCM: the DMA reads it
static int shown_red = -1;         // nothing written yet

unsigned leds_encode(uint8_t out[LEDS_BUF_SIZE], const uint8_t rgb[LEDS_DRIVERS][3]) {
    memset(out, 0, LEDS_BUF_SIZE);
    unsigned bit = 0;
    for (unsigned d = 0; d < LEDS_DRIVERS; d++) {
        const uint8_t grb[3] = { rgb[d][1], rgb[d][0], rgb[d][2] };
        for (unsigned c = 0; c < 3; c++) {
            for (int b = 7; b >= 0; b--) {
                const bool one = (grb[c] >> b) & 1;
                const unsigned high = one ? T1H : T0H;
                for (unsigned i = 0; i < high; i++, bit++)
                    out[bit / 8] |= (uint8_t)(0x80u >> (bit % 8));
                bit += (one ? T1 : T0) - high;
            }
        }
    }
    return (bit + RESET_BITS + 7) / 8;
}

static void write_leds(uint8_t red) {
    uint8_t rgb[LEDS_DRIVERS][3] = {
        { red, 0, 0 }, { red, 0, 0 }, { red, 0, 0 },
        { 0, 255, 0 }, // display backlight 100 %, every time: a glitch can't keep it dark
    };
    const unsigned len = leds_encode(buf, rgb);
    lcd_write_leds(buf, len);
    shown_red = red;
}

void leds_init(void) {
    if (LEDS) write_leds(0);
}

uint8_t leds_damage_red(int damagecount) {
    if (damagecount <= 0) return 0;
    // Doom tints the screen red with (damagecount + 7) / 8 of 8 steps; the LEDs start
    // brighter so that even a small hit shows.
    const int red = 96 + damagecount * 4;
    return red > 255 ? 255 : (uint8_t)red;
}

void leds_damage(int damagecount) {
    if (!LEDS) return;
    const uint8_t red = leds_damage_red(damagecount);
    if (red != shown_red) write_leds(red);
}
