// GBADoom platform layer ("e32" interface) for Prusa xBuddy and XLBuddy.
//
// Video: the engine renders 240x160 8-bit pixels (stored as 120x160 halfwords) into a
// single framebuffer in CCM. Each frame is scaled 2x to the 480x320 ILI9488: every
// source row becomes two identical 480-pixel display rows (2 x 1440 bytes RGB666),
// converted by the CPU into one of two line buffers while DMA sends the other.
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "input.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"

#include "doomdef.h"
#include "doomtype.h"
#include "d_event.h"
#include "d_main.h"
#include "global_data.h"
#include "i_system_e32.h"
#include "i_xbuddy.h"
#include "lprintf.h"


#define SRC_W 240 // bytes per source row
#define SRC_H 160

// ---------------------------------------------------------------------------
// Log ring buffer (engine lprintf output), shown on the error screen.
// ---------------------------------------------------------------------------

#define LOG_SIZE 1024
static char log_buf[LOG_SIZE];
static unsigned log_pos;

void xb_log_write(const char *s, unsigned int len) {
    while (len--) {
        log_buf[log_pos++ % LOG_SIZE] = *s++;
    }
}

static void log_tail(char *out, unsigned max_lines, unsigned out_size) {
    // last max_lines lines of the log, oldest first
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
// Video
// ---------------------------------------------------------------------------

static unsigned short framebuffer[SCREENWIDTH * SCREENHEIGHT] __attribute__((section(".ccm"), aligned(4)));
static uint8_t line_buf[2][LCD_W * 3 * 2] __attribute__((aligned(4))); // SRAM: DMA can't read CCM
static uint32_t pal666[256]; // B | G<<8 | R<<16, top 6 bits of each byte used
static uint32_t fps_frames, fps_t0, fps_value;
#ifdef XB_HIRES
// The hi-res build sends its 3D view strip by strip while the frame is drawn
// (I_XBuddyPushStrip); I_FinishUpdate then sends only the status bar, when it changed.
static bool strips_sent;  // this frame's 3D view is out
static bool sbar_valid;   // the display shows the status bar that hashes to sbar_sum
static uint32_t sbar_sum;
static uint32_t pal_serial; // counts palette changes: they recolour the status bar
#endif

void I_InitScreen_e32(void) {
    // Hardware was brought up in main(); nothing left to do.
}

void I_CreateBackBuffer_e32(void) {
    memset(framebuffer, 0, sizeof(framebuffer));
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
}

unsigned short *I_GetBackBuffer(void) { return framebuffer; }
unsigned short *I_GetFrontBuffer(void) { return framebuffer; }
int I_GetVideoWidth_e32(void) { return 120; }
int I_GetVideoHeight_e32(void) { return 160; }

void I_SetPallete_e32(const unsigned short *pal) {
    if (!pal) return;
    for (int i = 0; i < 256; i++) {
        const unsigned c = pal[i]; // GBA RGB15: R bits 0-4, G 5-9, B 10-14
        const uint32_t r = (c & 0x1F) << 3, g = ((c >> 5) & 0x1F) << 3, b = ((c >> 10) & 0x1F) << 3;
        pal666[i] = b | (g << 8) | (r << 16);
    }
#ifdef XB_HIRES
    pal_serial++;
#endif
}

static void convert_row(uint8_t *dst, const uint8_t *src) {
    // 240 source pixels -> 480 display pixels (each doubled), 3 bytes each, then the row twice.
    uint8_t *d = dst;
    for (int x = 0; x < SRC_W; x++) {
        const uint32_t c = pal666[src[x]];
        const uint8_t b = (uint8_t)c, g = (uint8_t)(c >> 8), r = (uint8_t)(c >> 16);
        d[0] = b; d[1] = g; d[2] = r;
        d[3] = b; d[4] = g; d[5] = r;
        d += 6;
    }
    memcpy(dst + LCD_W * 3, dst, LCD_W * 3);
}

#ifdef XB_HIRES
void I_XBuddyPushStrip(int s) {
    // Strip s: SCREENWIDTH x XB_VIEW_H bytes at the start of the frame buffer, 1:1 into its
    // columns of the display, 8 rows (2880 bytes) a DMA transfer.
    enum { ROWS = sizeof(line_buf[0]) / (SCREENWIDTH * 3) };
    const uint8_t *src = (const uint8_t *)framebuffer;
    board_kick_watchdog();
    lcd_set_window(s * SCREENWIDTH, 0, SCREENWIDTH, XB_VIEW_H);
    for (int y = 0; y < XB_VIEW_H; y += ROWS) {
        uint8_t *d = line_buf[(y / ROWS) & 1];
        const uint8_t *p = src + y * SCREENWIDTH;
        for (int i = 0; i < ROWS * SCREENWIDTH; i++) { // overlaps with DMA of the previous rows
            const uint32_t c = pal666[p[i]];
            d[0] = (uint8_t)c; d[1] = (uint8_t)(c >> 8); d[2] = (uint8_t)(c >> 16);
            d += 3;
        }
        lcd_write_bytes_dma(line_buf[(y / ROWS) & 1], ROWS * SCREENWIDTH * 3);
    }
    lcd_end_write();
    strips_sent = true;
}
#endif

static void post_keys(void) {
    static uint32_t prev;
    static const struct { uint32_t vk; int key; } map[] = {
        { VK_A, KEYD_A }, { VK_B, KEYD_B }, { VK_L, KEYD_L }, { VK_R, KEYD_R },
        { VK_UP, KEYD_UP }, { VK_DOWN, KEYD_DOWN }, { VK_LEFT, KEYD_LEFT }, { VK_RIGHT, KEYD_RIGHT },
        { VK_START, KEYD_START }, { VK_SELECT, KEYD_SELECT },
    };
    const bool attract = _g->gamestate == GS_DEMOSCREEN || _g->demoplayback;
    const uint32_t keys = input_update(_g->menuactive, attract);
    if (input_take_quit_prompt())
        M_XBuddyQuitPrompt(); // knob held 10 s: Doom asks, click = yes
    const uint32_t changed = keys ^ prev;
    prev = keys;
    if (!changed) return;
    event_t ev;
    // releases first, then presses (A+R weapon combo: both arrive in one batch)
    for (int pass = 0; pass < 2; pass++) {
        for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
            if (!(changed & map[i].vk)) continue;
            const bool down = keys & map[i].vk;
            if (down != (pass == 1)) continue;
            ev.type = down ? ev_keydown : ev_keyup;
            ev.data1 = map[i].key;
            D_PostEvent(&ev);
        }
    }
}

static bool quit_requested;

bool I_XBuddyHasTouch(void) { return input_has_touch(); }

void I_XBuddyQuit(void) { quit_requested = true; } // after this frame, see handle_quit

static void handle_quit(void) {
    if (quit_requested) {
        audio_silence();
        leds_off();
        lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
        lcd_text(16, 150, "Restarting into the bootloader...", 0xFFFFFF, 0x000000, 2);
        board_delay_ms(500);
        board_reboot_to_bootloader();
    }
}

void I_FinishUpdate_e32(const byte *srcBuffer, const unsigned short *pallete, const unsigned int width, const unsigned int height) {
    (void)width;
    (void)height;
    (void)pallete;
    board_kick_watchdog();
    const uint8_t *src = srcBuffer ? srcBuffer : (const uint8_t *)framebuffer;

#ifdef XB_HIRES
    int y0 = 0; // the first frame buffer row to send
    if (strips_sent) {
        // The 3D view is out: the status bar under it, if it (or the palette) changed.
        strips_sent = false;
        y0 = XB_VIEW_H / 2;
        uint32_t sum = pal_serial;
        const uint32_t *w = (const uint32_t *)(src + y0 * SRC_W);
        for (int i = 0; i < (SRC_H - y0) * SRC_W / 4; i++)
            sum = (sum ^ w[i]) * 16777619u;
        if (sbar_valid && sum == sbar_sum)
            y0 = SRC_H;
        sbar_sum = sum;
        sbar_valid = true;
    } else {
        sbar_valid = false; // the whole screen goes out
    }
    if (y0 < SRC_H) {
        lcd_set_window(0, 2 * y0, LCD_W, LCD_H - 2 * y0);
        for (int y = y0; y < SRC_H; y++) {
            uint8_t *buf = line_buf[y & 1];
            convert_row(buf, src + y * SRC_W); // overlaps with DMA of the previous row
            lcd_write_bytes_dma(buf, sizeof(line_buf[0]));
        }
        lcd_end_write();
    }
#else
    lcd_set_window(0, 0, LCD_W, LCD_H);
    for (int y = 0; y < SRC_H; y++) {
        uint8_t *buf = line_buf[y & 1];
        convert_row(buf, src + y * SRC_W); // overlaps with DMA of the previous row
        lcd_write_bytes_dma(buf, sizeof(line_buf[0]));
    }
    lcd_end_write();
#endif
    // The SPI is free until the next frame: red LEDs when the player is hit, the middle one
    // yellow while the muzzle flash of a gun lights the scene.
    leds_update(g_ms, _g->gamestate == GS_LEVEL, _g->player.damagecount, _g->player.extralight > 0);

    fps_frames++;
    if (g_ms - fps_t0 >= 1000) {
        fps_value = fps_frames;
        fps_frames = 0;
        fps_t0 = g_ms;
        lprintf("fps %d", (int)fps_value);
    }
    handle_quit();
}

void I_ProcessKeyEvents(void) {
    board_kick_watchdog();
    post_keys();
}

int I_GetTime_e32(void) {
    return (int)(((uint64_t)g_ms * 35u) / 1000u);
}

void I_Quit_e32(void) {
    board_reboot_to_bootloader();
}

// ---------------------------------------------------------------------------
// Errors
// ---------------------------------------------------------------------------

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

void I_Error(const char *error, ...) {
    static char msg[256];
    va_list v;
    va_start(v, error);
    // lsnprintf has no va_list variant: format via lvprintf into the log, then show the log tail.
    lvprintf(error, v);
    va_end(v);
    xb_log_write("\n", 1);
    log_tail(msg, 3, sizeof(msg));
    error_screen("prusa_doomed " XB_VERSION ": error", msg);
}

void fatal_fault(const char *what) {
    error_screen("prusa_doomed " XB_VERSION ": crash", what);
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------

extern int doom_main(int argc, const char *const *argv);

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
    lprintf("prusa_doomed %s, %s, touch: %s, fans: %s", XB_VERSION, board_describe(),
            has_touch ? "GT911" : "none", fans_describe());
    input_init(has_touch);

    static const char *const argv[] = { "doom", 0 };
    doom_main(1, argv);
    return 0;
}
