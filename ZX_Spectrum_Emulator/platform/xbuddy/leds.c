// Status LEDs under the display (xLCD): all three red for a while after the player is hit,
// the middle one yellow while a gun fires.
//
// Facts from Prusa-Firmware-Buddy (led_lcd_cs_selector.cpp, neopixel.hpp, led_manager.cpp,
// led_color.hpp, ProjectOptions.cmake HAS_LEDS = MK4, MK3.5, CORE One, CORE One L, XL):
//   - a chain of four WS2811-type drivers listens to the display's SPI (SPI6 MOSI) while
//     the display's chip select PD11 is high; low selects the display again,
//   - drivers 1-3 are the RGB LEDs, left, middle and right (status_leds_handler.cpp: its
//     "running left" animation lights 3, 2, 1; the bed LEDs copy the middle one), the green
//     channel of driver 4 is the display backlight: the official firmware sets it to 255
//     (100 %) when it starts,
//   - yellow is 255, 255, 0 (the official firmware's warning colour on these LEDs),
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

// What the LEDs show now; -1: nothing written yet.
static int shown_red = -1, shown_flash = -1;

// The red after a hit: its peak and when it starts to fade (until then it stays at the peak).
static uint8_t hit_peak;
static uint32_t fade_ms;
static int last_damage;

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

static void write_leds(uint8_t red, bool flash) {
    uint8_t rgb[LEDS_DRIVERS][3] = {
        { red, 0, 0 }, { red, 0, 0 }, { red, 0, 0 }, // left, middle, right (Prusa's order)
        { 0, 255, 0 }, // display backlight 100 %, every time: a glitch can't keep it dark
    };
    if (flash) {
        rgb[1][0] = 255; // yellow: Prusa's own warning colour on these LEDs
        rgb[1][1] = 255;
    }
    const unsigned len = leds_encode(buf, rgb);
    lcd_write_leds(buf, len);
    shown_red = red;
    shown_flash = flash;
}

void leds_init(void) {
    if (LEDS) write_leds(0, false);
}

uint8_t leds_hit_peak(int damagecount) {
    if (damagecount <= 0) return 0;
    const int red = 160 + damagecount * 4; // even a small hit clearly bright
    return red > 255 ? 255 : (uint8_t)red;
}

uint8_t leds_fade(uint8_t peak, int32_t fading_ms) {
    if (fading_ms <= 0) return peak;
    if (fading_ms >= LEDS_FADE_MS) return 0;
    // Square of the time left: the eye sees LED brightness about logarithmically, so this
    // looks like an even fade. Rounded up: the LEDs are dark only when the fade is over.
    const uint32_t left = LEDS_FADE_MS - (uint32_t)fading_ms;
    const uint32_t all = (uint32_t)LEDS_FADE_MS * LEDS_FADE_MS;
    return (uint8_t)(((uint32_t)peak * left * left + all - 1) / all);
}

void leds_update(uint32_t now_ms, bool in_level, int damagecount, bool muzzle_flash) {
    if (!LEDS) return;
    uint8_t red = 0;
    if (!in_level) {
        hit_peak = 0;
        last_damage = 0;
        muzzle_flash = false;
    } else {
        if (damagecount > last_damage) {
            // Doom adds each hit to damagecount and takes 1 off per tic: it grew, a new hit.
            const uint8_t was = hit_peak ? leds_fade(hit_peak, (int32_t)(now_ms - fade_ms)) : 0;
            const uint8_t peak = leds_hit_peak(damagecount);
            hit_peak = peak > was ? peak : was;
            fade_ms = now_ms + LEDS_HOLD_MS;
        } else if (damagecount > 0 && (int32_t)(now_ms - fade_ms) > 0) {
            fade_ms = now_ms; // the screen is still tinted red: keep the peak
        }
        last_damage = damagecount;
        if (hit_peak) {
            red = leds_fade(hit_peak, (int32_t)(now_ms - fade_ms));
            if (!red) hit_peak = 0;
        }
    }
    if (red != shown_red || (int)muzzle_flash != shown_flash) write_leds(red, muzzle_flash);
}

void leds_off(void) { leds_set_rgb(0, 0, 0); }

// zx-mk4: all three LEDs one colour (the backlight stays at 100 %).
void leds_set_rgb(uint8_t r, uint8_t g, uint8_t b) {
    static int16_t shown = -1;
    static uint8_t sr, sg, sb;
    if (!LEDS || (shown >= 0 && r == sr && g == sg && b == sb))
        return;
    uint8_t rgb[LEDS_DRIVERS][3] = {
        { r, g, b }, { r, g, b }, { r, g, b },
        { 0, 255, 0 },
    };
    const unsigned len = leds_encode(buf, rgb);
    lcd_write_leds(buf, len);
    shown = 1;
    sr = r;
    sg = g;
    sb = b;
}
