/*
 * prusa_carma render demo on the printer: BRender 1.3.2 (the renderer Carmageddon uses:
 * softrend + pentprim, 8-bit, 16-bit z-buffer) draws port/demo_scene.c's scenes, 256x128,
 * centred on the display, with the frame times on screen. No game, no game data: the
 * purpose is to measure the renderer on the real CPU and memory (HANDOFF.md, phase E) and to
 * prove the board code and the build of this folder.
 *
 * Controls: knob turn = next / previous scene, knob click = automatic scene change on/off,
 * knob held 10 s = restart into the bootloader; USB keyboard: arrows change the scene.
 *
 * Memory (DETAILS.md, Render demo): colour buffer, shade table and log in CCM (CPU only),
 * depth buffer, display line buffers (DMA) and the heap in SRAM.
 * Board code: platform/xbuddy (prusa_duke3d's, unchanged); rules in SAFETY.md.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "input.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"
#include "usb.h"

#include "brender.h"
#include "carma_port.h"
#include "controls.h"
#include "demo_scene.h"

#define XB_CCM __attribute__((section(".ccm")))

#define FB_X ((LCD_W - DEMO_W) / 2)
#define FB_Y 64

unsigned carma_frame_ms;
unsigned carma_frame_count;

/* --------------------------------------------------------------------------------------- */
/* Log ring buffer, shown on the error screen (stdout goes here, platform/xbuddy/syscalls.c) */
/* --------------------------------------------------------------------------------------- */
#define LOG_SIZE 1024
static char log_buf[LOG_SIZE] XB_CCM;
static unsigned log_pos;

void xb_log_write(const char* s, unsigned int len) {
    while (len--) {
        log_buf[log_pos++ % LOG_SIZE] = *s++;
    }
}

static int xb_printf(const char* fmt, ...) {
    char line[160];
    va_list v;
    int n;
    va_start(v, fmt);
    n = vsnprintf(line, sizeof line, fmt, v);
    va_end(v);
    if (n > (int)sizeof line - 1) {
        n = sizeof line - 1;
    }
    if (n > 0) {
        xb_log_write(line, (unsigned)n);
    }
    return n;
}

static void log_tail(char* out, unsigned max_lines, unsigned out_size) {
    unsigned n = log_pos < LOG_SIZE ? log_pos : LOG_SIZE;
    unsigned start = log_pos - n, lines = 0, i = log_pos, o = 0;
    while (i > start) {
        if (log_buf[(i - 1) % LOG_SIZE] == '\n' && i != log_pos && ++lines >= max_lines) {
            break;
        }
        i--;
    }
    for (; i < log_pos && o + 1 < out_size; i++) {
        out[o++] = log_buf[i % LOG_SIZE];
    }
    out[o] = 0;
}

/* --------------------------------------------------------------------------------------- */
/* Errors, quit (as prusa_duke3d's port/xb_main.c)                                          */
/* --------------------------------------------------------------------------------------- */
static void error_screen(const char* title, const char* msg) __attribute__((noreturn));
static void error_screen(const char* title, const char* msg) {
    static char tail[600] XB_CCM;
    board_safe_state();
    audio_silence();
    fans_fault();
    lcd_select();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 1);
    log_tail(tail, 14, sizeof tail);
    lcd_text(8, 100, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 300, "Click: restart into the bootloader (flash firmware from USB)", 0xFFFF00, 0x400000, 1);
    /* Busy loops only: this can run inside the HardFault handler. */
    while (!pin_read(GPIOG, 3)) {
        board_kick_watchdog();
    }
    for (volatile uint32_t i = 0; i < 2000000u; i++) {
        board_kick_watchdog();
    }
    while (pin_read(GPIOG, 3)) {
        board_kick_watchdog();
    }
    board_reboot_to_bootloader();
}

static void xb_error(const char* msg) __attribute__((noreturn));
static void xb_error(const char* msg) {
    xb_printf("%s\n", msg);
    error_screen("prusa_carma " XB_VERSION ": error", msg);
}

void fatal_fault(const char* what) { /* platform/xbuddy/board.c: fault handlers */
    error_screen("prusa_carma " XB_VERSION ": crash", what);
}

static void quit_to_bootloader(void) __attribute__((noreturn));
static void quit_to_bootloader(void) {
    audio_silence();
    leds_off();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(16, 150, "Restarting into the bootloader...", 0xFFFFFF, 0x000000, 2);
    board_delay_ms(500);
    board_reboot_to_bootloader();
}

/* BRender's warnings go to the log, its failures (out of memory, bad state) to the error screen. */
static void BR_CALLBACK br_warning(char* message) {
    xb_printf("%s\n", message);
}

static void BR_CALLBACK br_failure(char* message) {
    xb_error(message);
}

static br_diaghandler diag_handler = { "prusa_carma", br_warning, br_failure };

/* BRender's file system (core/std/stdfile.c) opens files through newlib: nothing to open here. */
int _open(const char* name, int flags, int mode) {
    (void)name;
    (void)flags;
    (void)mode;
    return -1;
}

/* Only the software renderer and its rasterisers: no output device (plain memory pixelmaps). */
void BR_CALLBACK _BrBeginHook(void) {
    struct br_device* BR_EXPORT BrDrv1SoftPrimBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1SoftRendBegin(char* arguments);

    BrDevAddStatic(NULL, BrDrv1SoftPrimBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1SoftRendBegin, NULL);
}

void BR_CALLBACK _BrEndHook(void) {
}

/* --------------------------------------------------------------------------------------- */
/* Time, stack                                                                             */
/* --------------------------------------------------------------------------------------- */
static uint32_t time_us(void) {
    uint32_t ms, v;
    do {
        ms = g_ms;
        v = SysTick->VAL;
    } while (ms != g_ms);
    return ms * 1000u + (SysTick->LOAD - v) / (SYSCLK_HZ / 1000000u);
}

/* The stack sits at the top of CCM above the CCM variables (xbuddy.ld). Its free part is
 * painted at start; the painted words still left at its bottom are counted every frame. */
#define STACK_PAINT 0xA5A5A5A5u
#define STACK_GUARD 512
extern uint32_t _eccm[], _estack[];
static unsigned stack_low = ~0u;

static void stack_paint(void) {
    volatile uint32_t here = 0;
    for (volatile uint32_t* w = _eccm; (uintptr_t)w < (uintptr_t)&here - 256; w++) {
        *w = STACK_PAINT;
    }
}

static unsigned stack_free(void) {
    const uint32_t* w = _eccm;
    unsigned n;
    while (w < _estack && *w == STACK_PAINT) {
        w++;
    }
    n = (unsigned)((uintptr_t)w - (uintptr_t)_eccm);
    if (n < stack_low) {
        stack_low = n;
    }
    return n;
}

/* --------------------------------------------------------------------------------------- */
/* Video                                                                                   */
/* --------------------------------------------------------------------------------------- */
static br_uint_8 colour_pixels[DEMO_W * DEMO_H] XB_CCM __attribute__((aligned(4)));
static br_uint_16 depth_pixels[DEMO_W * DEMO_H] __attribute__((aligned(4)));
static uint8_t line_buf[2][DEMO_W * 3] __attribute__((aligned(4))); /* SRAM: DMA can't read CCM */

/* The 8-bit frame through the palette (RGB888; the display takes the top 6 bits) as lines,
 * the CPU converting one while DMA sends the other. */
static void push_frame(const uint8_t* pal) {
    int y, x, buf = 0;
    lcd_set_window(FB_X, FB_Y, DEMO_W, DEMO_H);
    for (y = 0; y < DEMO_H; y++) {
        const uint8_t* s = colour_pixels + y * DEMO_W;
        uint8_t* d = line_buf[buf];
        for (x = 0; x < DEMO_W; x++) {
            const uint8_t* c = pal + 3 * s[x];
            d[0] = c[2]; /* the display takes B, G, R (platform/xbuddy/lcd.c) */
            d[1] = c[1];
            d[2] = c[0];
            d += 3;
        }
        lcd_write_bytes_dma(line_buf[buf], DEMO_W * 3); /* waits for the previous line */
        buf ^= 1;
    }
    lcd_end_write();
}

static void status_line(int scene, bool auto_cycle, uint32_t render_us, uint32_t push_us, uint32_t fps10) {
    char s[128];
    snprintf(s, sizeof s, "%d/%d %-18s %s", scene + 1, DEMO_SCENES, demo_scene_name(scene), auto_cycle ? "auto" : "    ");
    lcd_text(FB_X, FB_Y + DEMO_H + 12, s, 0xFFFFFF, 0x000000, 1);
    snprintf(s, sizeof s, "render %3u.%u ms  display %2u.%u ms  %2u.%u fps  ", (unsigned)(render_us / 1000),
        (unsigned)(render_us / 100 % 10), (unsigned)(push_us / 1000), (unsigned)(push_us / 100 % 10),
        (unsigned)(fps10 / 10), (unsigned)(fps10 % 10));
    lcd_text(FB_X, FB_Y + DEMO_H + 26, s, 0xFFFF00, 0x000000, 1);
    snprintf(s, sizeof s, "heap %u KB, peak %u KB  stack free %u B  ", (unsigned)(carma_mem_current() / 1024),
        (unsigned)(carma_mem_peak() / 1024), stack_low);
    lcd_text(FB_X, FB_Y + DEMO_H + 40, s, 0xC0C0C0, 0x000000, 1);
}

/* HID usage codes of the arrow keys */
#define KEY_RIGHT 0x4F
#define KEY_LEFT 0x50
#define KEY_DOWN 0x51
#define KEY_UP 0x52

int main(void) {
    br_pixelmap *colour, *depth;
    int scene = 0;
    bool auto_cycle = true, key_was = false;
    unsigned angle = 200, scene_frames = 0;
    uint32_t render_us = 0, push_us = 0, fps10 = 0, fps_frames = 0, fps_t0, status_t0;
    uint8_t mice = 0, keyboards = 0;
    bool has_touch;

    stack_paint();
    pin_setup(GPIOD, 13, PIN_IN_PU, 0); /* knob pull-ups before anything reads them */
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);
    audio_init();
    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    leds_init();
    has_touch = touch_init();
    input_init(has_touch);
    usb_init(); /* xBuddy: the USB-A port's power comes on (XLBuddy: nothing) */
    xb_printf("prusa_carma %s render demo%s, %s, touch: %s, fans: %s\n", XB_VERSION,
#ifdef CARMA_X87_DOUBLE
        " (x87 double)",
#else
        "",
#endif
        board_describe(), has_touch ? "GT911" : "none", fans_describe());
    lcd_text(FB_X, 12, "prusa_carma " XB_VERSION " render demo", 0xFFC000, 0x000000, 2);
#ifdef CARMA_X87_DOUBLE
    lcd_text(FB_X, 36, "BRender 1.3.2, upstream x87 emulation (software double)", 0xC0C0C0, 0x000000, 1);
#else
    lcd_text(FB_X, 36, "BRender 1.3.2 software renderer, x87 emulation in float", 0xC0C0C0, 0x000000, 1);
#endif
    lcd_text(FB_X, 292, "knob: scene, click: auto on/off, hold 10 s: bootloader", 0x808080, 0x000000, 1);

    BrDiagHandlerSet(&diag_handler);
    if (BrBegin() != BRE_OK) {
        xb_error("BrBegin failed");
    }
    BrDiagHandlerSet(&diag_handler);
    colour = BrPixelmapAllocate(BR_PMT_INDEX_8, DEMO_W, DEMO_H, colour_pixels, BR_PMAF_NORMAL);
    depth = BrPixelmapAllocate(BR_PMT_DEPTH_16, DEMO_W, DEMO_H, depth_pixels, BR_PMAF_NORMAL);
    if (colour == NULL || depth == NULL) {
        xb_error("no memory for the pixelmaps");
    }
    demo_init(colour, depth);
    xb_printf("demo ready: heap %u B, peak %u B\n", (unsigned)carma_mem_current(), (unsigned)carma_mem_peak());

    fps_t0 = status_t0 = g_ms;
    for (;;) {
        uint32_t t0, t1, t2, vk;
        bool key_now;

        t0 = time_us();
        demo_frame(scene, angle);
        t1 = time_us();
        push_frame(demo_palette());
        t2 = time_us();
        render_us = t1 - t0;
        push_us = t2 - t1;
        carma_frame_count++;

        board_kick_watchdog();
        if (stack_free() < STACK_GUARD) {
            xb_error("stack overflow: CCM nearly full");
        }
        usb_task();
        if (usb_over_current()) {
            xb_error("USB port over-current: the port is off. Unplug the USB device.");
        }
        if (usb_mice() != mice || usb_keyboards() != keyboards) {
            mice = usb_mice();
            keyboards = usb_keyboards();
            xb_printf("USB: %u mouse, %u keyboard interfaces\n", mice, keyboards);
        }
        leds_update(g_ms, false, 0, false);

        vk = input_update(true, false);
        key_now = controls_key_held(KEY_RIGHT) || controls_key_held(KEY_DOWN) || controls_key_held(KEY_LEFT) || controls_key_held(KEY_UP);
        if ((vk & VK_DOWN) || (key_now && !key_was && (controls_key_held(KEY_RIGHT) || controls_key_held(KEY_DOWN)))) {
            scene = (scene + 1) % DEMO_SCENES;
            scene_frames = 0;
        }
        if ((vk & VK_UP) || (key_now && !key_was && (controls_key_held(KEY_LEFT) || controls_key_held(KEY_UP)))) {
            scene = (scene + DEMO_SCENES - 1) % DEMO_SCENES;
            scene_frames = 0;
        }
        key_was = key_now;
        if (vk & VK_A) {
            auto_cycle = !auto_cycle;
        }
        if (input_take_quit_prompt()) {
            quit_to_bootloader(); /* knob held 10 s */
        }
        angle = (angle + 30) % 3600;
        if (auto_cycle && ++scene_frames >= 120) {
            scene = (scene + 1) % DEMO_SCENES;
            scene_frames = 0;
        }

        fps_frames++;
        if (g_ms - fps_t0 >= 1000) {
            fps10 = fps_frames * 10000u / (g_ms - fps_t0);
            xb_printf("fps %u.%u scene %d render %u us display %u us stack free %u B\n", (unsigned)(fps10 / 10),
                (unsigned)(fps10 % 10), scene, (unsigned)render_us, (unsigned)push_us, stack_low);
            fps_frames = 0;
            fps_t0 = g_ms;
        }
        if (g_ms - status_t0 >= 250) {
            status_line(scene, auto_cycle, render_us, push_us, fps10);
            status_t0 = g_ms;
        }
    }
}
