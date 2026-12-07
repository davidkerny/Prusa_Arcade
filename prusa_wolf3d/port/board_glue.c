// prusa_wolf3d on the printer: the engine's port (port/xb_port.h) on the board layer
// (platform/xbuddy): display, knob and touch, speaker, status LEDs, the error screen.
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "input.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"

#include "xb_port.h"

// ---------------------------------------------------------------------------
// Log ring buffer, shown on the error screen.
// ---------------------------------------------------------------------------

#define LOG_SIZE 1024
static char log_buf[LOG_SIZE];
static unsigned log_pos;

void xb_log_write(const char *s, unsigned int len) {
    while (len--)
        log_buf[log_pos++ % LOG_SIZE] = *s++;
}

void xb_log(const char *fmt, ...) {
    char line[160];
    va_list v;
    va_start(v, fmt);
    int n = vsnprintf(line, sizeof(line) - 1, fmt, v);
    va_end(v);
    if (n < 0) return;
    if (n > (int)sizeof(line) - 2) n = sizeof(line) - 2;
    line[n++] = '\n';
    xb_log_write(line, (unsigned)n);
}

static void log_tail(char *out, unsigned max_lines, unsigned out_size) {
    unsigned n = log_pos < LOG_SIZE ? log_pos : LOG_SIZE;
    unsigned start = log_pos - n, lines = 0, i = log_pos;
    while (i > start) {
        if (log_buf[(i - 1) % LOG_SIZE] == '\n' && i != log_pos && ++lines >= max_lines)
            break;
        i--;
    }
    unsigned o = 0;
    for (; i < log_pos && o + 1 < out_size; i++)
        out[o++] = log_buf[i % LOG_SIZE];
    out[o] = 0;
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------

uint32_t xb_ticks_ms(void) { return g_ms; }

void xb_delay_ms(uint32_t ms) {
    board_delay_ms(ms); // kicks the watchdog; SysTick keeps the knob, sound and fans going
}

// ---------------------------------------------------------------------------
// Video: rows of the 8-bit frame buffer through the palette into two line buffers
// (SRAM: DMA can't read CCM); the CPU converts one while DMA sends the other.
// ---------------------------------------------------------------------------

#define ROWS_PER_DMA 1 // 2 KB of SRAM saved; the next row is converted while one is sent
static uint8_t line_buf[2][LCD_W * 3 * ROWS_PER_DMA] __attribute__((aligned(4)));
static uint32_t fps_frames, fps_t0;

void xb_present(const uint8_t *fb, const uint32_t *pal666, int x, int y, int w, int h) {
    board_kick_watchdog();
    lcd_set_window((uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h);
    int buf = 0;
    for (int row = 0; row < h; row += ROWS_PER_DMA) {
        const int rows = h - row < ROWS_PER_DMA ? h - row : ROWS_PER_DMA;
        uint8_t *d = line_buf[buf];
        for (int r = 0; r < rows; r++) {
            const uint8_t *s = fb + (y + row + r) * LCD_W + x;
            for (int i = 0; i < w; i++) {
                const uint32_t c = pal666[s[i]];
                d[0] = (uint8_t)c;
                d[1] = (uint8_t)(c >> 8);
                d[2] = (uint8_t)(c >> 16);
                d += 3;
            }
        }
        lcd_write_bytes_dma(line_buf[buf], (uint32_t)(w * 3 * rows)); // waits for the previous one
        buf ^= 1;
    }
    lcd_end_write();
}

void xb_frame_done(bool in_level, int damagecount, bool muzzle_flash) {
    // The SPI is free until the next frame: red LEDs when hit, the middle one yellow on a shot.
    leds_update(g_ms, in_level, damagecount, muzzle_flash);
    fps_frames++;
    if (g_ms - fps_t0 >= 5000) {
        xb_log("fps %u.%u", (unsigned)(fps_frames / 5), (unsigned)(fps_frames * 2 % 10));
        fps_frames = 0;
        fps_t0 = g_ms;
    }
}

// ---------------------------------------------------------------------------
// Sound
// ---------------------------------------------------------------------------

void xb_sfx(const uint8_t *dp, uint32_t len, int volume) { sfx_play(dp, len, volume); }
void xb_music_start(const uint8_t *midi, uint32_t len) { music_start(midi, len); }
void xb_music_stop(void) { music_stop(); }
void xb_music_pause(bool paused) { music_pause(paused); }

// ---------------------------------------------------------------------------
// Data, touch
// ---------------------------------------------------------------------------

extern const uint8_t wolf_data_header[], wolf_data[]; // game_data.ld

const uint8_t *xb_pack(uint32_t *length) {
    *length = (uint32_t)wolf_data_header[20] | ((uint32_t)wolf_data_header[21] << 8)
        | ((uint32_t)wolf_data_header[22] << 16) | ((uint32_t)wolf_data_header[23] << 24);
    return *length ? wolf_data : NULL;
}

bool xb_has_touch(void) { return input_has_touch(); }

// ---------------------------------------------------------------------------
// Quit, errors
// ---------------------------------------------------------------------------

void xb_quit(void) {
    audio_silence();
    leds_off();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(16, 150, "Restarting into the bootloader...", 0xFFFFFF, 0x000000, 2);
    board_delay_ms(500);
    board_reboot_to_bootloader();
}

static void error_screen(const char *title, const char *msg) __attribute__((noreturn));
static void error_screen(const char *title, const char *msg) {
    // Re-assert the safe state (cheap and idempotent). From here on only polled code.
    board_safe_state();
    audio_silence();
    fans_fault();

    lcd_select(); // the display, even if the crash came during an LED write
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 2);
    static char tail[600];
    log_tail(tail, 12, sizeof(tail));
    lcd_text(8, 120, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 300, "Click: restart into the bootloader (flash firmware from USB)", 0xFFFF00, 0x400000, 1);

    // Wait for a fresh knob press. Busy loops only: SysTick may not run here
    // (this can be called from inside the HardFault handler).
    while (!pin_read(GPIOG, 3)) board_kick_watchdog();
    for (volatile uint32_t i = 0; i < 2000000u; i++) board_kick_watchdog();
    while (pin_read(GPIOG, 3)) board_kick_watchdog();
    board_reboot_to_bootloader();
}

void xb_fatal(const char *msg) {
    xb_log("%s", msg);
    error_screen("prusa_wolf3d " XB_VERSION ": error", msg);
}

void fatal_fault(const char *what) {
    error_screen("prusa_wolf3d " XB_VERSION ": crash", what);
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------

extern int wolf_main(int argc, char *argv[]);

int main(void) {
    // knob pins (pull-ups) before anything reads them
    pin_setup(GPIOD, 13, PIN_IN_PU, 0);
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);

    audio_init();
    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    leds_init(); // status LEDs off, backlight 100 %, as the official firmware starts

    const bool has_touch = touch_init();
    xb_log("prusa_wolf3d %s, %s, touch: %s, fans: %s", XB_VERSION, board_describe(),
           has_touch ? "GT911" : "none", fans_describe());
    input_init(has_touch);

    static char arg0[] = "wolf3d";
    static char *argv[] = { arg0, 0 };
    wolf_main(1, argv);
    return 0;
}
