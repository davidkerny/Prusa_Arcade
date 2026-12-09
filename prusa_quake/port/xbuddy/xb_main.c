/*
 prusa_quake on the printer: port/plat.h on the xBuddy board layer.

 Screen (480 x 320, knob right of it):
   x 0..159    left-thumb controls: joystick (top), buttons JUMP / WEAPON / MENU (bottom)
   x 160..479  the game, 320 x 200 1:1, rows 60..259 (status text above and below)
 Knob: turn = turn (menus: up/down), press = fire (menus: enter), hold 1 s = menu (Esc),
       hold 10 s = quit to the bootloader.
 USB-A: the stick with QUAKE/PAK0SLIM.PAK (FAT32/exFAT), optional keyboard (through a hub).

 Boot stages are shown as text lines and kept in qdbg (read it over SWD, see HANDOFF.md).
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "quakedef.h"   // first: the engine's types (byte, keys.h)
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "ff.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"
#include "usb.h"
extern uint8_t textureCacheBuffer[];

#include "plat.h"

#ifdef QUAKE_XFLASH
#define PAK_PATH "QUAKE/PAK0XF.PAK"   // full animation, skins 1/2 (tools/pakprep.py)
#else
#define PAK_PATH "QUAKE/PAK0SLIM.PAK"
#endif
#define GAME_X 160
#define GAME_Y 60

// ---------------------------------------------------------------------------
// Debug block for SWD: `arm-none-eabi-nm build/quake-xbuddy.elf | grep qdbg`, read 64 bytes.
// ---------------------------------------------------------------------------
enum {
    ST_RESET = 1, ST_SAFE, ST_LCD, ST_USB_VBUS, ST_STICK, ST_PAK, ST_CACHE, ST_ENGINE,
    ST_LEVEL, ST_PLAYING, ST_FATAL = 0xEE
};
typedef struct {
    uint32_t magic;          // 'QDBG'
    uint32_t stage;          // ST_*
    uint32_t error;          // != 0 after a fatal error (first chars of the message in msg)
    uint32_t ms;             // g_ms at the last update
    uint32_t frames;
    uint32_t fps_x10;        // over the last 5 s
    uint32_t pak_size;
    uint32_t cache_resident; // pcache_stats.resident_bytes
    uint32_t stick_misses;   // pcache_stats.misses (stick reads while playing)
    uint32_t usb_reads;      // pcache_stats.usb_reads
    uint32_t usb_irqs;
    uint32_t flash_erases;   // pcache_stats.erases
    uint32_t level_free;     // flash cache bytes left
    uint32_t frame_ms;       // last frame: total
    uint32_t present_ms;     // last frame: sending it to the display
    uint32_t stack_free;     // bytes of the stack never used so far (painted at boot)
    char msg[64];
    uint32_t usb_errors;     // failed stick reads (each one waits for the stick: stick_wait)
    uint32_t stick_waits;    // times the game paused for the stick
} qdbg_t;
__attribute__((used)) volatile qdbg_t qdbg = { .magic = 0x47424451 };
static void stick_wait(void);

// ---------------------------------------------------------------------------
// Breadcrumb: survives a reset (.noinit, CCM). The next boot shows where this one died.
// ---------------------------------------------------------------------------
typedef struct {
    uint32_t magic, sum;
    uint32_t boots, stage, progress, ms;
    const char *step;        // a string in this firmware's flash
    uint32_t fault, cfsr, hfsr, mmfar, bfar, pc, lr;
    uint32_t heals;          // 1: this start retries after plat_cache_heal()
} crumb_t;
#define CRUMB_MAGIC 0x51434231u   // 'QCB1'
__attribute__((section(".noinit"))) static crumb_t crumb;
static crumb_t last;   // the previous boot's, read at start
static uint32_t reset_cause;

static uint32_t crumb_sum(const crumb_t *c)
{
    const uint32_t *w = (const uint32_t *) c;
    uint32_t s = 0x1234567u;
    for (unsigned i = 2; i < sizeof *c / 4; i++)
        s = (s ^ w[i]) * 16777619u;
    return s;
}

static void crumb_set(uint32_t stage_id, const char *step, uint32_t progress)
{
    if (stage_id)
        crumb.stage = stage_id;
    if (step)
        crumb.step = step;
    crumb.progress = progress;
    crumb.ms = g_ms;
    crumb.sum = crumb_sum(&crumb);
}

void fault_note(uint32_t which, const uint32_t *old_sp)
{
    crumb.fault = which + 1;
    crumb.cfsr = SCB->CFSR;
    crumb.hfsr = SCB->HFSR;
    crumb.mmfar = SCB->MMFAR;
    crumb.bfar = SCB->BFAR;
    const uint32_t sp = (uint32_t) old_sp;
    const bool ok = (sp >= 0x10000000u && sp + 32 <= 0x10010000u) || (sp >= 0x20000100u && sp + 32 <= 0x20030000u);
    crumb.pc = ok ? old_sp[6] : 0;
    crumb.lr = ok ? old_sp[5] : 0;
    crumb_set(0, 0, crumb.progress);
}

static const char *step_name(const char *s)   // a pointer from the last boot: only if in our flash
{
    extern const uint8_t __flash_used_end[];
    return (uint32_t) s >= 0x08020200u && (uint32_t) s < (uint32_t) __flash_used_end ? s : "?";
}

static void crumb_boot(void)
{
    reset_cause = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    if (crumb.magic == CRUMB_MAGIC && crumb.sum == crumb_sum(&crumb))
        last = crumb;
    else
        memset(&last, 0, sizeof last);
    const uint32_t boots = last.magic ? last.boots + 1 : 1;
    memset(&crumb, 0, sizeof crumb);
    crumb.magic = CRUMB_MAGIC;
    crumb.boots = boots;
    crumb.heals = last.heals;   // cleared once a level runs
    crumb_set(ST_RESET, "reset", 0);
}

static const char *reset_text(uint32_t csr)
{
    static char s[64];
    snprintf(s, sizeof s, "%s%s%s%s%s%s%s", csr & RCC_CSR_IWDGRSTF ? "IWDG " : "", csr & RCC_CSR_WWDGRSTF ? "WWDG " : "",
             csr & RCC_CSR_SFTRSTF ? "software " : "", csr & RCC_CSR_PORRSTF ? "power-on " : "",
             csr & RCC_CSR_PINRSTF ? "pin " : "", csr & RCC_CSR_BORRSTF ? "brown-out " : "",
             csr & RCC_CSR_LPWRRSTF ? "low-power " : "");
    return s;
}

// MPU: 32 bytes below the stack, no access: an overflow faults (MemManage) at once instead of
// overwriting the zone; the fault handler then switches to a fresh stack.
static void stack_guard(void)
{
    extern uint32_t _sguard[];
    MPU->RNR = 0;
    MPU->RBAR = (uint32_t) _sguard;
    MPU->RASR = MPU_RASR_XN_Msk | (0u << MPU_RASR_AP_Pos) | (4u << MPU_RASR_SIZE_Pos) | MPU_RASR_ENABLE_Msk; // 2^(4+1)=32 B
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;
    SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_USGFAULTENA_Msk;
    __DSB();
    __ISB();
}

// ---------------------------------------------------------------------------
// Text log (boot screen, error screen)
// ---------------------------------------------------------------------------
#define LOG_SIZE 256
static char log_buf[LOG_SIZE];
static unsigned log_pos;
static int boot_line = -1;   // >= 0: boot screen shows each line

static void stage(uint32_t st, const char *fmt, ...)
{
    char line[96];
    va_list v;
    va_start(v, fmt);
    vsnprintf(line, sizeof line, fmt, v);
    va_end(v);
    if (st)
        qdbg.stage = st;
    qdbg.ms = g_ms;
    crumb_set(st, 0, 0);
    for (const char *s = line; *s; s++)
        log_buf[log_pos++ % LOG_SIZE] = *s;
    log_buf[log_pos++ % LOG_SIZE] = '\n';
    if (boot_line >= 0 && boot_line < 36)
        lcd_text(4, (uint16_t)(4 + 9 * boot_line++), line, 0xFFFFFF, 0x000000, 1);
}

void xb_log_write(const char *s, unsigned int len)   // newlib _write (syscalls.c)
{
    while (len--)
        log_buf[log_pos++ % LOG_SIZE] = *s++;
}

uint32_t SystemCoreClock = SYSCLK_HZ;   // TinyUSB's dwc2 PHY setup reads it

// Settings and savegames (the engine's NVM window): not stored on the printer yet (no
// writes to the stick or to flash for them): reads give erased bytes, writes are dropped.
void port_nvm_read(uint32_t offset, void *dest, unsigned length)
{
    (void) offset;
    memset(dest, 0xFF, length);
}

void port_nvm_write(uint32_t offset, const void *src, unsigned length)
{
    (void) offset, (void) src, (void) length;
}

void port_nvm_erase(uint32_t offset, unsigned length)
{
    (void) offset, (void) length;
}

// Engine init steps (Host_Init ...): breadcrumb + a status line while booting.
void plat_step(const char *name, uint32_t progress)
{
    board_kick_watchdog();
    crumb_set(0, name, progress);
    if (boot_line >= 0 && boot_line < 36)   // one line, rewritten (the next stage line replaces it)
    {
        char s[80];
        snprintf(s, sizeof s, "  step: %s %lu                              ", name, (unsigned long) progress);
        lcd_text(4, (uint16_t) (4 + 9 * boot_line), s, 0x808080, 0x000000, 1);
    }
}

void plat_log(const char *msg)
{
    while (*msg)
        log_buf[log_pos++ % LOG_SIZE] = *msg++;
}

static void log_tail(char *out, unsigned max_lines, unsigned out_size)
{
    unsigned n = log_pos < LOG_SIZE ? log_pos : LOG_SIZE, start = log_pos - n, lines = 0, i = log_pos;
    while (i > start)
    {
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
// Knob (from SysTick, as prusa_wolf3d's input.c)
// ---------------------------------------------------------------------------
static volatile int32_t enc_quarters;
static volatile bool btn_state;
static volatile uint32_t btn_press_ms;

void input_tick_1ms(void)
{
    static uint8_t enc_prev, enc_last_raw, btn_cnt;
    static bool btn_raw_prev;
    static const int8_t qdec[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    const uint8_t raw = (uint8_t) ((pin_read(GPIOD, 13) ? 1 : 0) | (pin_read(GPIOD, 12) ? 2 : 0));
    if (raw == enc_last_raw && raw != enc_prev)
    {
        enc_quarters += qdec[(enc_prev << 2) | raw];
        enc_prev = raw;
    }
    enc_last_raw = raw;
    const bool b = !pin_read(GPIOG, 3);
    if (b == btn_raw_prev)
    {
        if (btn_cnt < 5 && ++btn_cnt == 5 && b != btn_state)
        {
            btn_state = b;
            if (b)
                btn_press_ms = g_ms;
        }
    }
    else
        btn_cnt = 0;
    btn_raw_prev = b;
}

// ---------------------------------------------------------------------------
// Error screen, quit
// ---------------------------------------------------------------------------
static void wait_knob_click(void)
{
    while (!pin_read(GPIOG, 3))   // released first
        board_kick_watchdog();
    for (volatile uint32_t i = 0; i < 2000000u; i++)
        board_kick_watchdog();
    while (pin_read(GPIOG, 3))
        board_kick_watchdog();
}

static void error_screen(const char *title, const char *msg) __attribute__((noreturn));
static void error_screen(const char *title, const char *msg)
{
    board_safe_state();
    audio_silence();
    fans_fault();
    qdbg.stage = ST_FATAL;
    qdbg.error = 1;
    crumb_set(ST_FATAL, 0, crumb.progress);   // keep the step it died in
    strncpy((char *) qdbg.msg, msg, sizeof qdbg.msg - 1);
    lcd_select();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 1);
    extern uint8_t textureCacheBuffer[];   // the game is over: its buffer is free
    char *tail = (char *) textureCacheBuffer;
    log_tail(tail, 24, 900);
    lcd_text(8, 60, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 306, "Click: restart into the bootloader", 0xFFFF00, 0x400000, 1);
    wait_knob_click();
    board_reboot_to_bootloader();
}

void plat_fatal(const char *msg)
{
    error_screen("prusa_quake " XB_VERSION ": error", msg);
}

void fatal_fault(const char *what)
{
    error_screen("prusa_quake " XB_VERSION ": crash", what);
}

#ifdef QUAKE_XFLASH
#include "xflash.h"
#include "xcache.h"
static int xf_state = -1;   // -1 not tried, 0 W25Q64, 1 not
int plat_xf_ids(uint8_t a[2], uint8_t b[3])
{
    static uint8_t sa[2], sb[3];
    if (xf_state < 0)
        xf_state = xf_init(sa, sb) ? 1 : 0;
    memcpy(a, sa, 2);
    memcpy(b, sb, 3);
    return xf_state;
}
int plat_xf_read(uint32_t addr, void *dst, uint32_t len)
{
    return xf_read(addr, dst, len);
}
int plat_xf_program(uint32_t addr, const void *src, uint32_t len)
{
    const int r = xf_program(addr, src, len);
    if (r == -1)
        plat_fatal("xFLASH write refused by the range check (nothing written)");
    return r;
}
int plat_xf_erase4k(uint32_t addr)
{
    const int r = xf_erase4k(addr);
    if (r == -1)
        plat_fatal("xFLASH erase refused by the range check (nothing erased)");
    return r;
}
void plat_xcache_error(const char *msg)
{
    plat_log(msg);
    plat_log("\n");
    lcd_select();
    lcd_fill(0, LCD_H - 40, LCD_W, 40, 0x400000);
    lcd_text(8, LCD_H - 36, msg, 0xFFFF00, 0x400000, 1);
    lcd_text(8, LCD_H - 22, "Official FW needs its .bbf on the USB stick to reinstall resources.", 0xFFFFFF, 0x400000, 1);
    board_delay_ms(4000);
}

// SWD xFLASH backup/restore (tools/xflash_swd.py): the debugger sets xdump.magic and resets;
// the game then only serves read/write commands: read: xFLASH -> textureCacheBuffer (16 KB
// max); write: one 4 KB block from textureCacheBuffer, only through xflash.c (0x43000+:
// blocks 0-66 are never written by the game, so a backup of them never needs restoring).
typedef struct { uint32_t magic, cmd, addr, len, status, result; } xdump_t;
__attribute__((section(".noinit"), used)) volatile xdump_t xdump;
#define XDUMP_MAGIC 0x504D4458u   // "XDMP"
static void xdump_mode(void)
{
    if (xdump.magic != XDUMP_MAGIC)
        return;
    xdump.magic = 0;
    uint8_t a[2], b[3];
    xdump.result = (uint32_t) plat_xf_ids(a, b);
    xdump.cmd = 0;
    xdump.status = 1;
    stage(0, "SWD xFLASH backup/restore mode (tools/xflash_swd.py), chip %02X %02X: no game; power off to leave", a[0], a[1]);
    for (;;)
    {
        board_kick_watchdog();
        const uint32_t cmd = xdump.cmd, addr = xdump.addr, len = xdump.len;
        if (!cmd)
            continue;
        int r = -1;
        if (cmd == 1 && len <= 16384)
            r = xf_read(addr, textureCacheBuffer, len);
        else if (cmd == 2 && len == 4096)
        {
            r = xf_erase4k(addr);   // refuses below 0x43000
            if (!r)
                r = xf_program(addr, textureCacheBuffer, 4096);
        }
        xdump.result = (uint32_t) r;
        xdump.cmd = 0;
        xdump.status++;
    }
}

// Quit: delete the xFLASH cache (default) or keep it. Knob turn: change, click: go.
static void quit_xflash(void)
{
    if (xf_state != 0)
        return;
    while (btn_state)
        board_kick_watchdog();
    bool del = true;
    int32_t q = enc_quarters;
    const uint32_t t0 = g_ms;
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(16, 100, "xFLASH level cache (/quake on the printer's file system):", 0xFFFFFF, 0x000000, 1);
    lcd_text(16, 180, "Turn: change. Click: go. 15 s: delete.", 0x808080, 0x000000, 1);
    while (!btn_state && g_ms - t0 < 15000)
    {
        board_kick_watchdog();
        if (enc_quarters / 4 != q / 4)
        {
            del = !del;
            q = enc_quarters;
        }
        lcd_text(16, 130, del ? "> DELETE it (clean exit)   " : "> keep it (faster next time)", 0xFFFF00, 0x000000, 2);
        board_delay_ms(30);
    }
    if (del)
    {
        lcd_text(16, 220, "deleting /quake ...", 0xFFFFFF, 0x000000, 1);
        lcd_text(16, 236, xcache_delete(textureCacheBuffer) ? "delete FAILED (see HANDOFF)" : "deleted", 0xFFFFFF, 0x000000, 1);
        board_delay_ms(1500);
    }
}
#endif

void plat_quit(void)
{
    audio_silence();
    leds_off();
#ifdef QUAKE_XFLASH
    quit_xflash();
#endif
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(16, 150, "Restarting into the bootloader...", 0xFFFFFF, 0x000000, 2);
    board_delay_ms(500);
    board_reboot_to_bootloader();
}

// ---------------------------------------------------------------------------
// Time, sound
// ---------------------------------------------------------------------------
uint32_t plat_time_us(void)
{
    uint32_t ms, val;
    do
    {
        ms = g_ms;
        val = SysTick->VAL;
    } while (ms != g_ms);
    return ms * 1000u + (SYSCLK_HZ / 1000u - 1u - val) / (SYSCLK_HZ / 1000000u);
}

void plat_beep(const uint8_t *seq, unsigned len, int id)
{
    (void) id;
    sfx_play(seq, len, 15);
}

// ---------------------------------------------------------------------------
// Display: 8-bit rows through the palette into two SRAM line buffers (DMA can't read CCM)
// ---------------------------------------------------------------------------
extern uint8_t textureCacheBuffer[];   // free while a finished frame is sent (SRAM: DMA can read it)
#define line_buf ((uint8_t (*)[320 * 3]) textureCacheBuffer)
static uint32_t fps_frames, fps_t0, frame_t0;

void plat_present(const uint8_t *view, const uint8_t *bottom, const uint8_t *pal)
{
    uint32_t t0 = g_ms;
    board_kick_watchdog();
    const int rows = bottom ? 200 : VIEW_ROWS;
    lcd_set_window(GAME_X, GAME_Y, 320, (uint16_t) rows);
    int buf = 0;
    for (int y = 0; y < rows; y++)
    {
        const uint8_t *s = y < VIEW_ROWS ? view + 320 * y : bottom + 320 * (y - VIEW_ROWS);
        uint8_t *d = line_buf[buf];
        for (int i = 0; i < 320; i++)
        {
            const uint8_t *c = pal + 3 * s[i];   // RGB666: the display ignores the low 2 bits
            d[0] = c[2];   // the display takes B, G, R
            d[1] = c[1];
            d[2] = c[0];
            d += 3;
        }
        lcd_write_bytes_dma(line_buf[buf], 320 * 3);   // waits for the previous one
        buf ^= 1;
    }
    lcd_end_write();
    usb_task();
    if (!usb_drive_ready())
        stick_wait();   // paused until the same pak is back
    if (qdbg.stage < ST_PLAYING && pcache_stats.levels)
    {
        qdbg.stage = ST_PLAYING;
        crumb.heals = 0;   // the cache works
        crumb_set(ST_PLAYING, "playing", 0);
    }
    qdbg.present_ms = g_ms - t0;
    qdbg.frame_ms = g_ms - frame_t0;
    frame_t0 = g_ms;
    qdbg.frames++;
    qdbg.ms = g_ms;
    qdbg.cache_resident = pcache_stats.resident_bytes;
    qdbg.stick_misses = pcache_stats.misses;
    qdbg.usb_reads = pcache_stats.usb_reads;
    qdbg.flash_erases = pcache_stats.erases;
    qdbg.level_free = pcache_level_free();
    qdbg.usb_irqs = usb_irq_count();
    if ((qdbg.frames & 15) == 1)
    {
        extern uint32_t _sstack[];   // xbuddy.ld: lowest stack address
        const uint32_t *p = _sstack;
        while (*p == 0x5354434Bu)   // 'STCK'
            p++;
        qdbg.stack_free = (uint32_t) ((const uint8_t *) p - (const uint8_t *) _sstack);
        if (qdbg.stack_free < 64)
            plat_fatal("stack overflow (RAM too small for this scene)");
    }
    fps_frames++;
    if (g_ms - fps_t0 >= 5000)
    {
        qdbg.fps_x10 = fps_frames * 10000u / (g_ms - fps_t0);
        char s[64];
        snprintf(s, sizeof s, "%u.%u fps  stick reads %lu   ", (unsigned) (qdbg.fps_x10 / 10),
                 (unsigned) (qdbg.fps_x10 % 10), (unsigned long) pcache_stats.usb_reads);
        lcd_text(GAME_X, 264, s, 0x808080, 0x000000, 1);
        fps_frames = 0;
        fps_t0 = g_ms;
    }
}

// ---------------------------------------------------------------------------
// Controls
// ---------------------------------------------------------------------------
#define JOY_X 80
#define JOY_Y 110
#define JOY_R 64   // full speed at this distance
enum { B_JUMP, B_WEAPON, B_MENU, B_N };
static const struct { uint16_t x, y, w, h; const char *label; int key; } buttons[B_N] = {
    {0, 236, 78, 40, "JUMP", PK_JUMP},
    {82, 236, 78, 40, "WEAPON", PK_NEXTWEAPON},
    {0, 280, 160, 40, "MENU", K_ESCAPE},
};

static void draw_controls(void)
{
    lcd_fill(0, 0, 160, LCD_H, 0x000000);
    lcd_fill(JOY_X - JOY_R, JOY_Y - JOY_R, 2 * JOY_R, 2 * JOY_R, 0x202020);
    lcd_fill(JOY_X - 2, JOY_Y - JOY_R, 4, 2 * JOY_R, 0x404040);
    lcd_fill(JOY_X - JOY_R, JOY_Y - 2, 2 * JOY_R, 4, 0x404040);
    lcd_text(JOY_X - 12, JOY_Y - JOY_R - 12, "MOVE", 0x808080, 0x000000, 1);
    for (int i = 0; i < B_N; i++)
    {
        lcd_fill(buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h, 0x303030);
        lcd_text((uint16_t) (buttons[i].x + 6), (uint16_t) (buttons[i].y + 16), buttons[i].label, 0xE0E0E0, 0x303030, 1);
    }
}

void usb_key_cb(int u, int down)   // no HID in 0.1.0
{
    (void) u, (void) down;
}

void plat_input(plat_key_cb cb, float *forward, float *side, float *yaw)
{
    static int32_t enc_seen;
    static bool knob_down, hold_sent, fire_down;
    static uint8_t btn_down[B_N];
    usb_task();
    const bool game = port_in_game();
    // knob turn
    int32_t q = enc_quarters, d = q - enc_seen;
    if (game)
    {
        *yaw -= d * 3.0f;   // 6 degrees per detent (2 quarters), turn right = clockwise
        enc_seen = q;
    }
    else if (d >= 2 || d <= -2)
    {
        cb(d > 0 ? K_DOWNARROW : K_UPARROW, 1);
        cb(d > 0 ? K_DOWNARROW : K_UPARROW, 0);
        enc_seen += d > 0 ? 2 : -2;
    }
    // knob press: fire while held (menus: enter on release); hold 1 s = Esc; 10 s = quit
    const bool b = btn_state;
    if (b && !knob_down)
    {
        knob_down = true;
        hold_sent = false;
        if (game)
        {
            cb(PK_ATTACK, 1);
            fire_down = true;
        }
    }
    if (b && !hold_sent && g_ms - btn_press_ms > 1000)
    {
        hold_sent = true;
        if (fire_down)
        {
            cb(PK_ATTACK, 0);
            fire_down = false;
        }
        cb(K_ESCAPE, 1);
        cb(K_ESCAPE, 0);
    }
    if (b && g_ms - btn_press_ms > 10000)
        plat_quit();
    if (!b && knob_down)
    {
        knob_down = false;
        if (fire_down)
        {
            cb(PK_ATTACK, 0);
            fire_down = false;
        }
        else if (!hold_sent && !game)
        {
            cb(K_ENTER, 1);
            cb(K_ENTER, 0);
        }
    }
    // touch: joystick and buttons, left 160 px only
    static touch_point_t pts[5];
    static int npts;
    int n = touch_present() ? touch_poll(pts, 5) : -1;
    if (n >= 0)
        npts = n;
    else if (n == -1)
        npts = 0;
    float f = 0, s = 0;
    uint8_t now[B_N] = {0};
    for (int i = 0; i < npts; i++)
    {
        const int x = pts[i].x, y = pts[i].y;
        if (x >= 160)
            continue;
        if (y < 230)
        {
            float dx = (float) (x - JOY_X) / JOY_R, dy = (float) (y - JOY_Y) / JOY_R;
            f = dy < -1 ? 1 : dy > 1 ? -1 : -dy;
            s = dx < -1 ? -1 : dx > 1 ? 1 : dx;
            if (f > -0.15f && f < 0.15f)
                f = 0;
            if (s > -0.15f && s < 0.15f)
                s = 0;
        }
        for (int k = 0; k < B_N; k++)
            if (x >= buttons[k].x && x < buttons[k].x + buttons[k].w && y >= buttons[k].y &&
                y < buttons[k].y + buttons[k].h)
                now[k] = 1;
    }
    for (int k = 0; k < B_N; k++)
        if (now[k] != btn_down[k])
        {
            btn_down[k] = now[k];
            if (buttons[k].key == PK_NEXTWEAPON && !now[k])
                continue;   // a command, once per press
            cb(buttons[k].key, now[k]);
        }
    if (game)
    {
        *forward = f;
        *side = s;
    }
}

static bool knob_held(uint32_t ms)
{
    return btn_state && g_ms - btn_press_ms > ms;
}

// ---------------------------------------------------------------------------
// Game data: the pak on the stick
// ---------------------------------------------------------------------------
static FIL pak;
static DWORD clmt[64];   // fast seek map: up to 31 fragments

static uint8_t pak_head[16];   // the pak's first bytes, to know it again after a re-plug
static bool has_touch;
static void draw_controls(void);

// The stick is gone (or a read failed): wait until a stick with the same pak is back.
// Pauses the game (the caller is in the middle of a frame or a level load; it continues
// after the read). Holding the knob 3 s: bootloader.
static void stick_wait(void)
{
    qdbg.stick_waits++;
    lcd_select();
    lcd_fill(0, LCD_H - 28, LCD_W, 28, 0x400000);
    lcd_text(8, LCD_H - 22, "USB stick removed - plug it back (knob 3 s: quit)", 0xFFFF00, 0x400000, 1);
    for (;;)
    {
        usb_task();
        board_kick_watchdog();
        if (knob_held(3000))
            plat_quit();
        if (!usb_drive_ready())
            continue;
        uint8_t h[sizeof pak_head];
        UINT got;
        f_close(&pak);
        if (f_open(&pak, PAK_PATH, FA_READ) == FR_OK && f_size(&pak) == qdbg.pak_size &&
            f_read(&pak, h, sizeof h, &got) == FR_OK && got == sizeof h && !memcmp(h, pak_head, sizeof h))
            break;
        lcd_text(8, LCD_H - 10, "stick there, but not the same " PAK_PATH "     ", 0xFFFFFF, 0x400000, 1);
        board_delay_ms(500);
    }
    pak.cltbl = clmt;   // fast seek again (or off if too fragmented)
    if (f_lseek(&pak, CREATE_LINKMAP) != FR_OK)
        pak.cltbl = 0;
    lcd_fill(0, LCD_H - 28, LCD_W, 28, 0x000000);
    if (has_touch && boot_line < 0)
        draw_controls();
}

int plat_data_read(uint32_t off, void *dst, uint32_t len)
{
    for (;;)
    {
        UINT got;
        board_kick_watchdog();
        if (usb_drive_ready() && f_lseek(&pak, off) == FR_OK && f_read(&pak, dst, len, &got) == FR_OK && got == len)
            return 0;
        qdbg.usb_errors++;
        stick_wait();
    }
}


static uint32_t open_pak(void)
{
    uint32_t t0 = g_ms;
    bool shown = false;
    while (!usb_drive_ready())
    {
        usb_task();
        board_kick_watchdog();
        if (!shown && g_ms - t0 > 3000)
        {
            shown = true;
            stage(0, "No USB stick yet. Insert the stick with " PAK_PATH " (FAT32/exFAT).");
            stage(0, "Hold the knob 2 s: back to the bootloader.");
        }
        if (shown && (g_ms - t0) % 2000 == 0)
            lcd_text(4, 310, usb_info(), 0x808080, 0x000000, 1);
        if (knob_held(2000))
            plat_quit();
    }
    stage(ST_STICK, "USB stick mounted (%lu ms)", (unsigned long) (g_ms - t0));
    FRESULT r = f_open(&pak, PAK_PATH, FA_READ);
    if (r != FR_OK)
    {
        stage(0, "%s not found on the stick (FatFs error %d).", PAK_PATH, (int) r);
        stage(0, "Copy it there (see README), then restart. Knob click: bootloader.");
        while (!btn_state)
            usb_task();
        plat_quit();
    }
    clmt[0] = sizeof clmt / sizeof clmt[0];
    pak.cltbl = clmt;
    if (f_lseek(&pak, CREATE_LINKMAP) != FR_OK)
    {
        pak.cltbl = 0;   // too fragmented: slower seeks, still works
        stage(0, "pak file fragmented: fast seek off");
    }
    qdbg.pak_size = (uint32_t) f_size(&pak);
    UINT got;
    if (f_read(&pak, pak_head, sizeof pak_head, &got) != FR_OK || got != sizeof pak_head)
        plat_fatal("cannot read " PAK_PATH);
    stage(ST_PAK, "%s: %lu bytes", PAK_PATH, (unsigned long) qdbg.pak_size);
    return qdbg.pak_size;
}

// ---------------------------------------------------------------------------
// Flash cache region: everything goes through flash_cache.c (the only flash writer, with
// its own checks). A refusal or failure stops the game (error screen), never the printer.
// CACHE=off builds have no flash writer at all.
// ---------------------------------------------------------------------------
static pflash_sector_t sectors[24];
static int nsectors;

#ifndef QUAKE_CACHE_OFF
#include "flash_cache.h"
extern const uint8_t __cache_start[], __flash_used_end[];   // xbuddy.ld

int plat_flash_sectors(const pflash_sector_t **s)
{
    if (!nsectors)
    {
        const fc_sector_t *f;
        const int n = fc_cache_sectors(&f);
        for (int i = 0; i < n; i++)
        {
            sectors[i].base = (uint8_t *) f[i].base;
            sectors[i].size = f[i].size;
            sectors[i].num = f[i].num;
        }
        nsectors = n;
    }
    *s = sectors;
    return nsectors;
}

void plat_flash_erase(int i)
{
    if (i < 0 || i >= nsectors)
        plat_fatal("flash erase refused (bad index); the printer is not affected");
    char s[48];
    snprintf(s, sizeof s, "erasing flash sector %d   ", sectors[i].num);
    lcd_text(GAME_X, 50, s, 0x808080, 0x000000, 1);
    const int r = fc_erase(sectors[i].num);
    if (r == -1)
        plat_fatal("flash erase refused by the range check; the printer is not affected");
    if (r)
        plat_cache_heal("flash erase failed");
}

void plat_flash_program(uint8_t *dst, const uint8_t *src, uint32_t len)
{
    const int r = fc_program((uint32_t) dst, src, len);
    if (r == -1)
        plat_fatal("flash write refused by the range check; the printer is not affected");
    if (r)
        plat_cache_heal("flash write failed");
}

// Every cache sector that is not blank: erased (knob held at start, or a retry after
// plat_cache_heal). Only through plat_flash_erase / flash_cache.c.
static void cache_erase_all(const char *why)
{
    const pflash_sector_t *s;
    const int n = plat_flash_sectors(&s);
    stage(0, "%s: erasing the whole flash cache", why);
    for (int i = 0; i < n; i++)
    {
        const uint32_t *w = (const uint32_t *) s[i].base;
        uint32_t k = s[i].size / 4;
        while (k && *w == 0xFFFFFFFFu)
            w++, k--;
        if (k)
            plat_flash_erase(i);
        board_kick_watchdog();
    }
}

void plat_cache_heal(const char *why)
{
    if (crumb.heals)   // this start was the retry already
        plat_fatal(why);
    crumb.heals = 1;
    crumb_set(0, why, 0);
    lcd_select();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000040);
    lcd_text(8, 8, "Flash cache rebuilt: restarting", 0xFFFF00, 0x000040, 2);
    lcd_text(8, 40, why, 0xFFFFFF, 0x000040, 1);
    board_delay_ms(2000);
    board_reboot();   // the game again (no update flag): the next start erases the cache
    for (;;)
        ;
}
#else
int plat_flash_sectors(const pflash_sector_t **s)
{
    *s = sectors;
    return 0;
}
void plat_flash_erase(int i)
{
    (void) i;
    plat_fatal("CACHE=off build: no flash writes");
}
void plat_flash_program(uint8_t *dst, const uint8_t *src, uint32_t len)
{
    (void) dst, (void) src, (void) len;
    plat_fatal("CACHE=off build: no flash writes");
}
void plat_cache_heal(const char *why)
{
    plat_fatal(why);
}
#endif

// ---------------------------------------------------------------------------
// Hardware test screen: CACHE=off builds, or when the flash cache is disabled. Knob, touch,
// beeper, USB stick read speed; nothing is written anywhere.
// ---------------------------------------------------------------------------
static void test_screen(const char *why) __attribute__((noreturn));
static void test_screen(const char *why)
{
    stage(0, "%s", why);
    stage(0, "Hardware test (no game): turn/press the knob, touch the left side.");
    stage(0, "Hold the knob 3 s: back to the bootloader.");
    // USB read speed: 256 KB sequential, 100 random 1 KB reads
    static uint8_t *buf;
    buf = textureCacheBuffer;
    uint32_t t0 = g_ms, n = 0;
    for (uint32_t off = 0; off < 256 * 1024 && off + 4096 <= qdbg.pak_size; off += 4096, n += 4096)
        if (plat_data_read(off, buf, 4096))
            plat_fatal("USB read failed");
    const uint32_t seq_ms = g_ms - t0 ? g_ms - t0 : 1;
    t0 = g_ms;
    uint32_t r = 12345;
    for (int i = 0; i < 100; i++)
    {
        r = r * 1103515245u + 12345u;
        if (plat_data_read((r >> 8) % (qdbg.pak_size - 1024), buf, 1024))
            plat_fatal("USB read failed");
    }
    const uint32_t rnd_ms = g_ms - t0;
    stage(0, "USB: sequential %lu KB/s, random 1 KB read %lu.%02lu ms", (unsigned long) (n / seq_ms),
          (unsigned long) (rnd_ms / 100), (unsigned long) (rnd_ms % 100));
    qdbg.frame_ms = rnd_ms / 100;   // test mode: random read ms
    qdbg.present_ms = n / seq_ms;   // test mode: sequential KB/s
    int32_t last_q = enc_quarters;
    bool last_b = false;
    for (;;)
    {
        usb_task();
        board_kick_watchdog();
        static touch_point_t pts[5];
        int k = touch_present() ? touch_poll(pts, 5) : -1;
        char s[96];
        snprintf(s, sizeof s, "knob %5ld  button %d  touch %d: %3d,%3d      ", (long) enc_quarters, btn_state,
                 k < 0 ? 0 : k, k > 0 ? pts[0].x : 0, k > 0 ? pts[0].y : 0);
        lcd_text(4, 300, s, 0xFFFF00, 0x000000, 1);
        if (btn_state != last_b || enc_quarters != last_q)
        {
            static const uint8_t beep[] = {0, 0, 4, 0, 60, 60, 60, 60};
            if (btn_state && !last_b)
                sfx_play(beep, sizeof beep, 15);
            last_b = btn_state;
            last_q = enc_quarters;
        }
        if (knob_held(3000))
            plat_quit();
        qdbg.ms = g_ms;
        board_delay_ms(20);
    }
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------
void port_data_init(uint32_t pak_size);

int main(void)
{
    {   // paint the free stack, for qdbg.stack_free
        extern uint32_t _sstack[];
        uint32_t *p = _sstack, *sp;   // above the MPU guard
        __asm volatile("mov %0, sp" : "=r"(sp));
        while (p < sp - 16)
            *p++ = 0x5354434Bu;
    }
    qdbg.stage = ST_RESET;
    crumb_boot();
    stack_guard();
    pin_setup(GPIOD, 13, PIN_IN_PU, 0);   // knob
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);
    qdbg.stage = ST_SAFE;   // board_init(): heaters off, steppers disabled, fans as idle
    audio_init();
    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    leds_init();
    boot_line = 0;
    stage(ST_LCD, "prusa_quake " XB_VERSION " (%s), boot %lu, reset: %s", board_describe(), (unsigned long) crumb.boots,
          reset_text(reset_cause));
    if (last.magic)
    {
        stage(0, "previous boot ended at stage %lu, step '%s' %lu, %lu ms after start", (unsigned long) last.stage,
              step_name(last.step), (unsigned long) last.progress, (unsigned long) last.ms);
        if (last.fault)
            stage(0, "  fault %lu CFSR %08lx HFSR %08lx MMFAR %08lx BFAR %08lx PC %08lx LR %08lx",
                  (unsigned long) last.fault, (unsigned long) last.cfsr, (unsigned long) last.hfsr,
                  (unsigned long) last.mmfar, (unsigned long) last.bfar, (unsigned long) last.pc, (unsigned long) last.lr);
    }
    stage(0, "heaters off, steppers disabled, fans: %s", fans_describe());
#ifdef QUAKE_XFLASH
    xdump_mode();   // only when the debugger asked for it
#endif
    has_touch = touch_init();
    stage(0, "touch: %s", has_touch ? "GT911" : "none (knob only)");
    usb_init();
    stage(ST_USB_VBUS, "USB host on, port power on");
    const uint32_t size = open_pak();
#ifdef QUAKE_CACHE_OFF
    test_screen("CACHE=off build: no flash cache, so no game");
#else
    if (!fc_init((uint32_t) __cache_start, (uint32_t) __flash_used_end))
        test_screen(fc_status());   // the cache stays off: no flash writes at all
    stage(ST_CACHE, "flash cache: %lu KB at 0x%08lx, rebuilt at every start (hold the knob: erase all)",
          (unsigned long) ((0x08200000u - (uint32_t) __cache_start) >> 10), (unsigned long) (uint32_t) __cache_start);
    const bool knob = btn_state;
    if (knob)
        cache_erase_all("knob held");
    else if (crumb.heals)
        cache_erase_all("retry after a cache error");
#ifdef QUAKE_XFLASH
    if (knob)
        stage(0, "knob held: deleting the xFLASH cache /quake: %s", xcache_delete(textureCacheBuffer) ? "nothing to delete / failed" : "done");
#endif
#endif
    port_data_init(size);
#ifdef QUAKE_XFLASH
    stage(0, "%s", xcache.msg);
#endif
    stage(ST_ENGINE, "engine init");
    plat_step("Z_Init", 0);
    Z_Init();
    plat_step("Cvar_Init", 0);
    Cvar_Init();
    memset(_g, 0, sizeof(global_data_t));
    plat_step("Host_Init", 0);
    Host_Init(NULL);
    stage(ST_LEVEL, "loading level (copying it to flash)");
    boot_line = -1;
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    if (has_touch)
        draw_controls();
    float oldtime = Sys_FloatTime();
    for (;;)
    {
        float newtime = Sys_FloatTime();
        Host_Frame(newtime - oldtime);
        oldtime = newtime;
        leds_update(g_ms, true, 0, false);
    }
}
