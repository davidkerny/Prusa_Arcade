// ZX Spectrum for Prusa MK4 (xBuddy): start-up, memory, the platform functions the app
// uses (plat_*, vport_*) and the error screen.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "audio.h"
#include "board.h"
#include "emu.h"
#include "fans.h"
#include "input.h"
#include "knob.h"
#include "lcd.h"
#include "leds.h"
#include "plat.h"
#include "touch.h"
#include "usb.h"
#include "video.h"

// ---------------------------------------------------------------------------
// Memory: 8 RAM banks of 16 KB and 32 KB of ROM. Three banks go to the CPU-only CCM
// (nothing there is ever read by DMA), the rest and everything DMA touches stay in SRAM.
// ---------------------------------------------------------------------------

static uint8_t ccm_banks[3][0x4000] __attribute__((section(".ccm"), aligned(4)));
static uint8_t sram_banks[5][0x4000] __attribute__((aligned(4)));
static uint8_t rom_mem[0x8000] __attribute__((aligned(4)));

// ---------------------------------------------------------------------------
// Log (only shown on the error screen)
// ---------------------------------------------------------------------------

#define LOG_SIZE 4096u
static char log_buf[LOG_SIZE];
static uint32_t log_pos;

static void log_put(const char *s, unsigned len) {
    for (unsigned i = 0; i < len; i++)
        log_buf[log_pos++ % LOG_SIZE] = s[i];
}

// Whole lines; a line equal to the one before is only counted ("  ^ N x"), so a repeating
// message can't push the interesting ones out.
void xb_log_write(const char *s, unsigned int len) {
    static char line[128], prev[128];
    static unsigned n, repeats;
    for (unsigned i = 0; i < len; i++) {
        const char c = s[i];
        if (c == '\r')
            continue;
        if (c != '\n') {
            if (n < sizeof line - 1)
                line[n++] = c;
            continue;
        }
        line[n] = 0;
        if (!strcmp(line, prev)) {
            repeats++;
        } else {
            if (repeats) {
                char r[24];
                const int k = snprintf(r, sizeof r, "  ^ %u x\n", repeats + 1);
                log_put(r, (unsigned)k);
                repeats = 0;
            }
            log_put(line, n);
            log_put("\n", 1);
            memcpy(prev, line, n + 1);
        }
        n = 0;
    }
}

// The last `lines` lines of the log into out.
static void log_tail(char *out, unsigned lines, unsigned size) {
    uint32_t start = log_pos > LOG_SIZE ? log_pos - LOG_SIZE : 0;
    uint32_t p = log_pos;
    unsigned n = 0;
    while (p > start && n <= lines) {
        if (log_buf[(p - 1) % LOG_SIZE] == '\n')
            n++;
        if (n > lines)
            break;
        p--;
    }
    unsigned o = 0;
    for (; p < log_pos && o + 1 < size; p++)
        out[o++] = log_buf[p % LOG_SIZE];
    out[o] = 0;
}

// ---------------------------------------------------------------------------
// Error screen: shown on a crash, waits for the knob, then the bootloader.
// ---------------------------------------------------------------------------

static void error_screen(const char *title, const char *msg) __attribute__((noreturn));
static void error_screen(const char *title, const char *msg) {
    __disable_irq(); // from here on only polled code
    GPIOB->BSRR = (1u << (1 + 16)) | (1u << (0 + 16)); // heaters off (they already are)
    GPIOG->BSRR = 1u << (10 + 16);
    audio_silence();
    fans_fault();

    lcd_select(); // the display, even if the crash came during an LED write
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 2);
    static char tail[600];
    log_tail(tail, 12, sizeof tail);
    lcd_text(8, 120, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 296, "Stiskni knoflik: restart do bootloaderu", 0xFFFFFF, 0x400000, 1);

    // knob button: released first, then pressed (polled, no SysTick here)
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);
    unsigned stable = 0;
    bool seen_up = false;
    for (;;) {
        board_kick_watchdog();
        for (volatile int i = 0; i < 16800; i++) {} // ~1 ms
        const bool down = !pin_read(GPIOG, 3);
        if (!down) {
            stable = 0;
            seen_up = true;
        } else if (seen_up && ++stable > 30) {
            board_reboot_to_bootloader();
        }
    }
}

void fatal_fault(const char *what) __attribute__((noreturn));
void fatal_fault(const char *what) {
    char msg[96];
    snprintf(msg, sizeof msg, "%s\nCFSR %08lx\nHFSR %08lx\nBFAR %08lx", what, (unsigned long)SCB->CFSR,
             (unsigned long)SCB->HFSR, (unsigned long)SCB->BFAR);
    error_screen("ZX Spectrum: chyba", msg);
}

// newlib assert()
void __assert_func(const char *file, int line, const char *func, const char *expr) {
    (void)func;
    char msg[160];
    snprintf(msg, sizeof msg, "assert %.60s\n%.60s:%d", expr, file, line);
    error_screen("ZX Spectrum: chyba", msg);
}

// ---------------------------------------------------------------------------
// Platform for the app (plat.h)
// ---------------------------------------------------------------------------

uint32_t plat_ms(void) { return g_ms; }

void plat_log_tail(char *out, unsigned lines, unsigned size) { log_tail(out, lines, size); }

void plat_poll(void) {
    static uint32_t touch_ms, knob_ms;
    board_kick_watchdog();
    usb_task();

    const uint32_t now = g_ms;
    if (now - knob_ms >= 5) {
        knob_ms = now;
        input_knob(knob_take_steps(), knob_pressed());
    }
    if (touch_present() && now - touch_ms >= 20) {
        touch_ms = now;
        touch_point_t p[2];
        const int n = touch_poll(p, 2);
        if (n >= 0) {
            int16_t xs[2], ys[2];
            for (int i = 0; i < n && i < 2; i++) {
                xs[i] = (int16_t)p[i].x;
                ys[i] = (int16_t)p[i].y;
            }
            input_touch((uint8_t)(n > 2 ? 2 : n), xs, ys);
        }
    }
}

bool plat_drive_ready(void) { return usb_drive_ready(); }
const char *plat_usb_info(void) { return usb_info(); }

void plat_leds(uint8_t r, uint8_t g, uint8_t b) {
    if (video_idle())
        leds_set_rgb(r, g, b);
}

void plat_quit(void) {
    video_stop();
    audio_silence();
    leds_off();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(24, 140, "Restart do bootloaderu...", 0xFFFFFF, 0x000000, 2);
    board_delay_ms(300);
    board_reboot_to_bootloader();
}

// ---------------------------------------------------------------------------
// Display port for video.c: bands go out by DMA, the interrupt starts the next one.
// ---------------------------------------------------------------------------

void vport_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) { lcd_set_window(x, y, w, h); }
void vport_dma(const uint8_t *data, uint32_t len) { lcd_write_bytes_dma_cb(data, len, video_dma_done); }

uint32_t vport_irq_save(void) {
    const uint32_t s = __get_PRIMASK();
    __disable_irq();
    return s;
}

void vport_irq_restore(uint32_t s) { __set_PRIMASK(s); }

// ---------------------------------------------------------------------------

int main(void) {
    knob_init();
    audio_init();
    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    leds_init();
    touch_init();
    usb_init();
    printf("ZX MK4 start, %s\n", fans_describe());

    uint8_t *banks[8] = {
        sram_banks[0], ccm_banks[0], sram_banks[1], ccm_banks[1],
        ccm_banks[2], sram_banks[2], sram_banks[3], sram_banks[4],
    };
    emu_init(rom_mem, banks);
    app_run();
    plat_quit();
}
