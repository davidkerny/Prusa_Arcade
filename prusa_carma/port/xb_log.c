/*
 * The printer's log, error screen and fault handler of the game's image (port/xb_plat.h), as in
 * the render demo (xb_demo.c): a small ring buffer that takes what the game and the C library
 * print, shown with the error; a fault shows its registers too: a program counter outside the
 * image (0x08020200 up to the image's end) is a function the snapshot left out as loader-only
 * code (tools/emu/racecode.py, libreach.py): port/xb_plat.h.
 */
#include "xb_plat.h"
#include "xb_game_io.h"

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "lcd.h"
#include "leds.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LOG_SIZE 1024
static char log_buf[LOG_SIZE];
static unsigned log_pos;

void xb_log_write(const char* s, unsigned int len) {
    while (len--) {
        log_buf[log_pos++ % LOG_SIZE] = *s++;
    }
}

int xb_printf(const char* fmt, ...) {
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

static void hex8(char* out, uint32_t v) {
    static const char digits[] = "0123456789abcdef";
    int i;
    for (i = 7; i >= 0; i--) {
        out[i] = digits[v & 15];
        v >>= 4;
    }
}

/* No printf here: this can run inside a fault, with the C library's state anywhere. */
void xb_error_screen(const char* title, const char* msg, const uint32_t* frame) __attribute__((noreturn));
void xb_error_screen(const char* title, const char* msg, const uint32_t* frame) {
    static char tail[600];
    static char regs[] = "pc xxxxxxxx  lr xxxxxxxx  sp xxxxxxxx  cfsr xxxxxxxx  bfar xxxxxxxx";
    board_safe_state();
    audio_silence();
    fans_fault();
    xgio_stop();
    lcd_select();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 1);
    if (frame != NULL) {
        hex8(regs + 3, frame[6]);
        hex8(regs + 16, frame[5]);
        hex8(regs + 29, (uint32_t)(uintptr_t)frame);
        hex8(regs + 44, SCB->CFSR);
        hex8(regs + 59, SCB->BFAR);
        lcd_text(8, 52, regs, 0xFFFFFF, 0x400000, 1);
        lcd_text(8, 66, "please photograph this screen", 0xC0C0C0, 0x400000, 1);
    }
    log_tail(tail, 14, sizeof tail);
    lcd_text(8, 100, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 300, "Click the knob: restart. Other firmware: its .bbf on a USB stick, reset button", 0xFFFF00,
        0x400000, 1);
    /* Busy loops only: this can run inside a fault handler. */
    while (!pin_read(GPIOG, 3)) {
        board_kick_watchdog();
    }
    for (volatile uint32_t i = 0; i < 2000000u; i++) {
        board_kick_watchdog();
    }
    while (pin_read(GPIOG, 3)) {
        board_kick_watchdog();
    }
    board_reboot();
}

void xb_fatal(const char* what) {
    xb_printf("%s\n", what);
    xb_error_screen("prusa_carma " XB_VERSION ": error", what, NULL);
}

/* platform/xbuddy/board.c's fault handlers end here (before xb_boot.c installs its own) */
void fatal_fault(const char* what) {
    xb_error_screen("prusa_carma " XB_VERSION ": crash", what, NULL);
}

/* The jump that faulted went to a function the image does not hold: no drive of the PC test ever
 * entered it (tools/emu/racecode.py), so tools/printer/printer.ld gave it an address outside the
 * chip's flash. Go on as if it had returned 0: most often it is something that happens rarely and
 * that the race can do without; the log and the pause menu say where it was. */
unsigned xb_missing;
uint32_t xb_missing_pc;

static int missing_function(uint32_t* frame) {
    extern const uint8_t __loader_start[], __loader_end[]; /* printer.ld */
    const uint32_t pc = frame[6];
    if (pc < (uint32_t)__loader_start || pc >= (uint32_t)__loader_end
        || !(SCB->CFSR & (SCB_CFSR_IBUSERR_Msk | SCB_CFSR_IACCVIOL_Msk))) {
        return 0;
    }
    SCB->CFSR = SCB->CFSR; /* write 1 to clear */
    xb_missing++;
    xb_missing_pc = pc;
    frame[0] = 0;                                      /* r0 */
    frame[6] = frame[5] & ~1u;                         /* pc = lr */
    frame[7] = (frame[7] & ~0x0600FC00u) | 0x01000000u; /* no IT block, Thumb */
    return 1;
}

__attribute__((used)) void xb_fault_c(uint32_t* frame, uint32_t vector) {
    static const char* const names[] = { "NMI", "HardFault", "MemManage", "BusFault", "UsageFault" };
    if (missing_function(frame)) {
        return;
    }
    xb_error_screen("prusa_carma " XB_VERSION ": crash", vector >= 2 && vector <= 6 ? names[vector - 2] : "fault",
        frame);
}

/* The exception frame (r0-r3, r12, lr, pc, xpsr) is on the stack in use when it happened. */
__attribute__((naked)) void xb_fault(void) {
    __asm volatile(
        "tst lr, #4        \n"
        "ite eq            \n"
        "mrseq r0, msp     \n"
        "mrsne r0, psp     \n"
        "mrs r1, ipsr      \n"
        "b xb_fault_c      \n");
}
