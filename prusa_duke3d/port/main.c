// prusa_duke3d 0.0.x: board bring-up stub. The engine (engine/) is not linked yet; this
// firmware only proves the board layer copied from prusa_wolf3d: safe state, display,
// knob, touch, fans, LEDs, the error screen and the way back to the bootloader.
// The screen shows the input state live, so a printer test also checks knob and touch.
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

// ---------------------------------------------------------------------------
// Log ring buffer (stdout goes here, see syscalls.c), shown on the error screen.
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

// Unused by the stub; the engine port fills it (input.c calls it per tic).
#include "i_xbuddy.h"

// ---------------------------------------------------------------------------
// Errors, quit
// ---------------------------------------------------------------------------

static void error_screen(const char *title, const char *msg) __attribute__((noreturn));
static void error_screen(const char *title, const char *msg) {
    board_safe_state();
    audio_silence();
    fans_fault();

    lcd_select();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 2);
    static char tail[600];
    log_tail(tail, 12, sizeof(tail));
    lcd_text(8, 120, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 300, "Click: restart into the bootloader (flash firmware from USB)", 0xFFFF00, 0x400000, 1);

    // Busy loops only: this can run inside the HardFault handler.
    while (!pin_read(GPIOG, 3)) board_kick_watchdog();
    for (volatile uint32_t i = 0; i < 2000000u; i++) board_kick_watchdog();
    while (pin_read(GPIOG, 3)) board_kick_watchdog();
    board_reboot_to_bootloader();
}

void fatal_fault(const char *what) { error_screen("prusa_duke3d " XB_VERSION ": crash", what); }

static void quit_to_bootloader(void) __attribute__((noreturn));
static void quit_to_bootloader(void) {
    audio_silence();
    leds_off();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(16, 150, "Restarting into the bootloader...", 0xFFFFFF, 0x000000, 2);
    board_delay_ms(500);
    board_reboot_to_bootloader();
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------

extern const uint8_t duke_data_header[]; // xbuddy.ld: "DUKE3D-DATA-HDR!", version, length

int main(void) {
    pin_setup(GPIOD, 13, PIN_IN_PU, 0); // knob A/B/button pull-ups before anything reads them
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);

    audio_init();
    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    leds_init();

    const bool has_touch = touch_init();
    input_init(has_touch);
    xb_log("prusa_duke3d %s, %s, touch: %s, fans: %s", XB_VERSION, board_describe(),
           has_touch ? "GT911" : "none", fans_describe());

    uint32_t data_len;
    memcpy(&data_len, duke_data_header + 20, 4);

    lcd_text(16, 16, "prusa_duke3d " XB_VERSION " - board test", 0xFFC000, 0, 2);
    lcd_text(16, 48, "Duke Nukem 3D engine: not ported yet.", 0xFFFFFF, 0, 2);
    char line[96];
    snprintf(line, sizeof line, "%s, touch: %s", board_describe(), has_touch ? "GT911" : "none");
    lcd_text(16, 80, line, 0xC0C0C0, 0, 1);
    snprintf(line, sizeof line, "fans: %s, data pack: %lu bytes", fans_describe(), (unsigned long)data_len);
    lcd_text(16, 96, line, 0xC0C0C0, 0, 1);
    lcd_text(16, 288, "Turn/click the knob, touch the screen. Hold the knob 10 s to quit.", 0xFFFF00, 0, 1);

    int detents = 0;
    uint32_t last_keys = ~0u;
    for (;;) {
        const uint32_t keys = input_update(true, false);
        const int d = input_take_detents();
        detents += d;
        if (keys != last_keys || d) {
            snprintf(line, sizeof line, "keys 0x%03lx  knob %+5d   ", (unsigned long)keys, detents);
            lcd_text(16, 140, line, 0xFFFFFF, 0, 2);
            last_keys = keys;
        }
        if (input_take_quit_prompt())
            quit_to_bootloader();
        board_delay_ms(20); // kicks the watchdog
    }
}
