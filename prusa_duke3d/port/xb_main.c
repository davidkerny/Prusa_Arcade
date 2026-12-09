// prusa_duke3d on the printer: the port's platform hooks (port/duke_port.h) on the board layer
// (platform/xbuddy): display, knob and touch, USB mouse and keyboard, beeper, status LEDs, the
// error screen.
//
// The same image also runs under qemu-arm (Linux user mode) as tools/cachegen: entry
// xb_cachegen_entry instead of Reset_Handler, no hardware touched, files through Linux system
// calls. It plays a script and records next-hack's "internal flash" cache at the very
// addresses the printer will have it (same ELF, so every pointer in it is right), or checks
// an existing one (the ARM test run).
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "i_xbuddy.h"
#include "input.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"
#include "usb.h"

#include "controls.h"
#include "duke_port.h"
#include "graphics.h"
#include "script.h"

int dn3dmain(int argc, char **argv);

static bool in_qemu;            // tools/cachegen run

// ---------------------------------------------------------------------------
// Log ring buffer, shown on the error screen (stdout and the engine's printf go here).
// ---------------------------------------------------------------------------
#define LOG_SIZE 1024
static char log_buf[LOG_SIZE] XB_CCM;
static unsigned log_pos;
static long sys_call(long n, long a, long b, long c, long d, long e, long f);

void xb_log_write(const char *s, unsigned int len)
{
    if (in_qemu) { sys_call(4, 1, (long)s, len, 0, 0, 0); return; }
    while (len--)
        log_buf[log_pos++ % LOG_SIZE] = *s++;
}

int xb_printf(const char *fmt, ...)
{
    char line[160];
    va_list v;
    va_start(v, fmt);
    int n = vsnprintf(line, sizeof line, fmt, v);
    va_end(v);
    if (n > (int)sizeof line - 1) n = sizeof line - 1;
    if (n > 0) xb_log_write(line, (unsigned)n);
    return n;
}

static void log_tail(char *out, unsigned max_lines, unsigned out_size)
{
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
// Errors, quit
// ---------------------------------------------------------------------------
static void error_screen(const char *title, const char *msg) __attribute__((noreturn));
static void error_screen(const char *title, const char *msg)
{
    board_safe_state();
    audio_silence();
    fans_fault();
    lcd_select();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x400000);
    lcd_text(8, 8, title, 0xFFFF00, 0x400000, 2);
    lcd_text(8, 32, msg, 0xFFFFFF, 0x400000, 1);
    static char tail[600] XB_CCM;
    log_tail(tail, 14, sizeof tail);
    lcd_text(8, 100, tail, 0xC0C0C0, 0x400000, 1);
    lcd_text(8, 300, "Click: restart into the bootloader (flash firmware from USB)", 0xFFFF00, 0x400000, 1);
    // Busy loops only: this can run inside the HardFault handler.
    while (!pin_read(GPIOG, 3)) board_kick_watchdog();
    for (volatile uint32_t i = 0; i < 2000000u; i++) board_kick_watchdog();
    while (pin_read(GPIOG, 3)) board_kick_watchdog();
    board_reboot_to_bootloader();
}

void xb_error(const char *msg)
{
    if (in_qemu) {
        xb_printf("cachegen: ERROR at frame %u: %s\n", script_frame_no(), msg);
        sys_call(248, 1, 0, 0, 0, 0, 0); // exit_group(1)
    }
    xb_printf("%s\n", msg);
    error_screen("prusa_duke3d " XB_VERSION ": error", msg);
}

void fatal_fault(const char *what)
{
    if (in_qemu) xb_error(what);
    error_screen("prusa_duke3d " XB_VERSION ": crash", what);
}

static void quit_to_bootloader(void) __attribute__((noreturn));
static void quit_to_bootloader(void)
{
    audio_silence();
    leds_off();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    lcd_text(16, 150, "Restarting into the bootloader...", 0xFFFFFF, 0x000000, 2);
    board_delay_ms(500);
    board_reboot_to_bootloader();
}

void xb_quit(void) // the menu's Quit, as the other prusa_arcade games
{
    if (in_qemu) xb_error("quit");
    quit_to_bootloader();
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
static uint64_t qemu_us; // virtual time under qemu, as the PC host test

uint32_t xb_time_us(void)
{
    if (in_qemu) return (uint32_t)(qemu_us += 20);
    uint32_t ms, v;
    do {
        ms = g_ms;
        v = SysTick->VAL;
    } while (ms != g_ms);
    return ms * 1000u + (SysTick->LOAD - v) / (SYSCLK_HZ / 1000000u);
}

void xb_wait_ms(uint32_t ms)
{
    if (in_qemu) { qemu_us += 1000ull * ms; return; }
    board_delay_ms(ms);
}

// ---------------------------------------------------------------------------
// Input: knob + touch (platform/xbuddy/input.c) -> next-hack's gamepad keys, then the USB mouse
// and keyboard and the double tap forward (port/controls.c)
//   menus: knob turn = up/down, click = select, hold 1 s = back
//   game:  knob turn = turn, click = fire + open/use, hold 1 s = menu,
//          touch left half top/bottom = walk forward/back (double tap forward = jump),
//          right half tap = next weapon
// ---------------------------------------------------------------------------
static uint16_t keys_now;
static int32_t turn_acc; // knob, mouse (qemu: script) turning the engine has not taken yet, + = left
static uint8_t fire_frames;

static void usb_poll(void) // twice a frame: a mouse report is fetched again only after this
{
    static uint8_t mice, keyboards;
    usb_task();
    if (usb_over_current()) xb_error("USB port over-current: the port is off. Unplug the USB device.");
    if (usb_mice() != mice || usb_keyboards() != keyboards) {
        mice = usb_mice();
        keyboards = usb_keyboards();
        xb_printf("USB: %u mouse, %u keyboard interfaces\n", mice, keyboards);
    }
}

static void update_input(void)
{
    const bool menu = xb_in_menu();
    usb_poll();
    const uint32_t vk = input_update(menu, false);
    xb_ticcmd_extra_t x;
    I_XBuddyTiccmd(&x);
    uint16_t k = 0;
    if (vk & VK_UP) k |= XK_UP;
    if (vk & VK_DOWN) k |= XK_DOWN;
    if (menu) {
        if (vk & VK_A) k |= XK_ENTER;
        if (vk & (VK_B | VK_START)) k |= XK_ESC;
    } else {
        if (vk & VK_START) k |= XK_ESC;
        if (x.clicks) fire_frames = 4;
        if (fire_frames) { k |= XK_FIRE | XK_USE; fire_frames--; }
        if (x.weapon_next) k |= XK_NEXTWEAPON;
        k |= XK_RUN;
    }
    // 65536 = 360 degrees, + = left; summed until the engine takes it (a frame may have no tic)
    if (menu) turn_acc = 0;
    else turn_acc += x.angleturn;
    keys_now = controls_frame(k, menu, g_ms, &turn_acc);
}

uint16_t xb_keys(void) { return keys_now; }

void xb_analog(int32_t *turn, int32_t *move, int32_t *strafe)
{
    *move = *strafe = 0;
    *turn = turn_acc; // the joystick's turning axis (port/duke_port.c), read once per game tic
    turn_acc = 0;
}

void xb_sound(int num, int distance)
{
    (void)num;
    (void)distance; // shortcut: no beeper effects yet, see HANDOFF.md
}

// ---------------------------------------------------------------------------
// Video: 320 x rows of 8-bit pixels, centred on the 480x320 display, through the palette
// (RGB666 as the display takes it) into two half-line buffers (next-hack's DMA line buffers
// in displayData, SRAM: DMA can't read CCM); the CPU converts one while DMA sends the other.
// ---------------------------------------------------------------------------
#define FB_W 320
#define FB_H 240
#define FB_X ((LCD_W - FB_W) / 2)
#define FB_Y ((LCD_H - FB_H) / 2)
static uint32_t fps_frames, fps_t0;

// Stack check: the stack sits at the top of CCM, above the CCM variables (xbuddy.ld). Its free
// part is painted at start; once per frame the painted words still left at its bottom are
// counted, and the game stops with an error before the stack could reach the variables.
#define STACK_PAINT 0xA5A5A5A5u
#define STACK_GUARD 512
extern uint32_t _eccm[], _estack[];
static unsigned stack_low = ~0u;

static void stack_paint(void)
{
    volatile uint32_t here = 0;
    for (volatile uint32_t *w = _eccm; (uintptr_t)w < (uintptr_t)&here - 256; w++) *w = STACK_PAINT;
}

static unsigned stack_free(void) // bytes never used since stack_paint()
{
    const uint32_t *w = _eccm;
    while (w < _estack && *w == STACK_PAINT) w++;
    const unsigned n = (unsigned)((uintptr_t)w - (uintptr_t)_eccm);
    if (n < stack_low) stack_low = n;
    return n;
}

void xb_frame(const uint8_t *fb, const uint8_t *pal, int rows)
{
    if (stack_free() < STACK_GUARD) xb_error("stack overflow: CCM nearly full");
    if (in_qemu) {
        qemu_us += 33333;
        if (script_frame(fb, pal)) {
            xb_printf("cachegen: end of script at frame %u, flash cache %u KB\n", script_frame_no(), xb_flash_used() / 1024);
            extern void xb_cachegen_done(void);
            xb_cachegen_done();
        }
        const bool menu = xb_in_menu(); // the script's knob and keys, as update_input() the real ones
        if (menu) turn_acc = 0;
        else turn_acc += script_turn();
        keys_now = controls_frame(script_keys(), menu, script_frame_no() * 33u, &turn_acc);
        return;
    }
    board_kick_watchdog();
    usb_poll();
    lcd_set_window(FB_X, FB_Y, FB_W, (uint16_t)rows);
    int buf = 0;
    for (int h = 0; h < rows * 2; h++) { // half lines: 480 B each
        const uint8_t *s = fb + h * (FB_W / 2);
        uint8_t *line = (uint8_t *)displayData.displayDmaLineBuffer[buf], *d = line;
        for (int i = 0; i < FB_W / 2; i++) {
            const uint8_t *c = pal + 3 * s[i];
            d[0] = c[0];
            d[1] = c[1];
            d[2] = c[2];
            d += 3;
        }
        lcd_write_bytes_dma(line, FB_W / 2 * 3); // waits for the previous one
        buf ^= 1;
    }
    lcd_end_write();
    leds_update(g_ms, !xb_in_menu(), 0, false);

    update_input();
    if (input_take_quit_prompt()) quit_to_bootloader(); // knob held 10 s
    fps_frames++;
    if (g_ms - fps_t0 >= 5000) {
        xb_printf("fps %u.%u, stack free %u B\n", (unsigned)(fps_frames / 5), (unsigned)(fps_frames * 2 % 10), stack_low);
        fps_frames = 0;
        fps_t0 = g_ms;
    }
}

// ---------------------------------------------------------------------------
// Data
// ---------------------------------------------------------------------------
extern const uint8_t duke_data_header[], duke_data[]; // xbuddy.ld

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void start(uint8_t *cache_ram, int record)
{
    static char a0[] = "duke3d";
    static char *argv[] = {a0, 0};
    const uint32_t cache_ofs = rd32(duke_data + 16), cache_size = rd32(duke_data + 20);
    if (record)
        xb_port_init(duke_data, cache_ram, 0x0A000000u - (uint32_t)(uintptr_t)cache_ram, 1); // to the end of the qemu mapping
    else
        xb_port_init(duke_data, (uint8_t *)duke_data + cache_ofs, cache_size, 0);
    dn3dmain(1, argv);
    xb_error("dn3dmain returned");
}

int main(void)
{
    stack_paint();
    pin_setup(GPIOD, 13, PIN_IN_PU, 0); // knob pull-ups before anything reads them
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);
    audio_init();
    lcd_init();
    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    leds_init();
    const bool has_touch = touch_init();
    input_init(has_touch);
    usb_init(); // xBuddy: the USB-A port's power comes on (XLBuddy: nothing)
    xb_printf("prusa_duke3d %s, %s, touch: %s, fans: %s\n", XB_VERSION, board_describe(),
              has_touch ? "GT911" : "none", fans_describe());
    if (rd32(duke_data_header + 20) == 0 || memcmp(duke_data, XB_PACK_MAGIC, 8))
        xb_error("no game data: build with make GRP=path/to/DUKE3D.GRP bbf");
    if (rd32(duke_data + 20) == 0) xb_error("data pack without the flash cache (tools/cachegen)");
    lcd_text(FB_X, FB_Y + FB_H / 2, "Loading Duke Nukem 3D...", 0xFFC000, 0, 2);
    start(0, 0);
    return 0;
}

// ---------------------------------------------------------------------------
// tools/cachegen under qemu-arm: Linux system calls, no hardware.
//   argv: PACK SCRIPT OUTDIR MODE [probe]   (MODE: record | verify)
// record writes OUTDIR/cache.bin; both modes write the screenshots. probe: the stack gets
// 256 KB more room above CCM, to measure how deep the engine really goes.
// ---------------------------------------------------------------------------
static long sys_call(long n, long a, long b, long c, long d, long e, long f)
{
    register long r7 __asm__("r7") = n;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r4 __asm__("r4") = e;
    register long r5 __asm__("r5") = f;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}
enum { SYS_READ = 3, SYS_WRITE = 4, SYS_OPEN = 5, SYS_CLOSE = 6, SYS_MPROTECT = 125, SYS_MMAP2 = 192 };

static const char *q_outdir;
static uint8_t *q_cache;
static bool q_record;
static uintptr_t q_stack_top;

static long q_open(const char *path, int flags) { return sys_call(SYS_OPEN, (long)path, flags, 0644, 0, 0, 0); }

static uint32_t q_read_all(const char *path, uint8_t *dst, uint32_t max)
{
    long fd = q_open(path, 0);
    if (fd < 0) xb_error(path);
    uint32_t n = 0;
    long r;
    while (n < max && (r = sys_call(SYS_READ, fd, (long)(dst + n), max - n, 0, 0, 0)) > 0) n += (uint32_t)r;
    sys_call(SYS_CLOSE, fd, 0, 0, 0, 0, 0);
    return n;
}

static void q_write(const char *name, const void *data, uint32_t len)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", q_outdir, name);
    long fd = q_open(p, 01 | 0100 | 01000); // O_WRONLY | O_CREAT | O_TRUNC
    if (fd < 0) xb_error(p);
    sys_call(SYS_WRITE, fd, (long)data, len, 0, 0, 0);
    sys_call(SYS_CLOSE, fd, 0, 0, 0, 0, 0);
}

void script_write_file(const char *name, const void *data, uint32_t len) { q_write(name, data, len); }

void *script_mem(uint32_t size) // qemu only: fresh pages outside the board's memory map
{
    static uintptr_t next = 0x30000000u;
    const uintptr_t p = next;
    size = (size + 4095) & ~4095u;
    if (sys_call(SYS_MMAP2, (long)p, (long)size, 3, 0x32, -1, 0) != (long)p) xb_error("mmap");
    next += size;
    return (void *)p;
}

void xb_cachegen_done(void)
{
    extern char _heap_start[], _heap_end[];
    extern void *_sbrk(int);
    const uint32_t *w = _eccm;
    while (*w == STACK_PAINT) w++;
    xb_printf("cachegen: stack used %u B (of %u on the printer), heap used %u B (of %u)\n",
              (unsigned)(q_stack_top - (uintptr_t)w), (unsigned)((uintptr_t)_estack - (uintptr_t)_eccm),
              (unsigned)((char *)_sbrk(0) - _heap_start), (unsigned)(_heap_end - _heap_start));
    if (q_record) {
        q_write("cache.bin", q_cache, xb_flash_used());
    }
    sys_call(248, 0, 0, 0, 0, 0, 0); // exit_group(0)
}

static int q_main(int argc, char **argv)
{
    in_qemu = true;
    if (argc != 5) xb_error("usage: cachegen PACK SCRIPT OUTDIR record|verify");
    q_outdir = argv[3];
    q_record = !strcmp(argv[4], "record");
    // The pack goes where the bbf puts it: right after the image (duke_data). That page is
    // mapped with the code; open it up, and map the rest.
    uintptr_t page = (uintptr_t)duke_data & ~4095u;
    const uintptr_t end = 0x0A000000u; // more than the 2 MB flash: test runs with every tile
    if (sys_call(SYS_MPROTECT, (long)page, 4096, 7, 0, 0, 0) == 0) page += 4096; // shared with code
    if (sys_call(SYS_MMAP2, (long)page, (long)(end - page), 3, 0x32, -1, 0) != (long)page)
        xb_error("mmap flash");
    q_read_all(argv[1], (uint8_t *)duke_data, (uint32_t)(end - (uintptr_t)duke_data));
    if (!q_record) { // as in the printer's flash: a write to the pack or its flash cache faults
        const uintptr_t ro = (uintptr_t)duke_data & ~4095u;
        if (sys_call(SYS_MPROTECT, (long)ro, (long)(end - ro), 5, 0, 0, 0)) // PROT_READ | PROT_EXEC
            xb_error("mprotect");
    }
    uint8_t *script_text = script_mem(65536);
    script_text[q_read_all(argv[2], script_text, 65535)] = 0;
    script_load((char *)script_text);
    if (q_record) {
        // record next to where it will be: duke_data + the pack, 4-aligned
        long fd = q_open(argv[1], 0);
        long size = sys_call(19, fd, 0, 2, 0, 0, 0); // lseek(fd, 0, SEEK_END)
        sys_call(SYS_CLOSE, fd, 0, 0, 0, 0, 0);
        q_cache = (uint8_t *)duke_data + ((size + 3) & ~3);
        start(q_cache, 1);
    }
    start(0, 0);
    return 0;
}

// ELF entry for qemu-arm: Linux puts argc, argv[] on its stack; we run on the firmware's
// stack (top of CCM): same depth limit, and Linux's stack sits at 0x40000000 where the
// engine sees "external flash".
__attribute__((naked, noreturn, used)) void xb_cachegen_entry(void)
{
    __asm volatile("ldr r0, [sp]      \n"
                   "add r1, sp, #4    \n"
                   "bl xb_cachegen_c  \n"
                   "b .               \n");
}

static int q_argc;
static char **q_argv;

static __attribute__((noreturn, used)) void q_on_ccm_stack(void)
{
    stack_paint();
    q_main(q_argc > 5 ? 5 : q_argc, q_argv);
    sys_call(248, 1, 0, 0, 0, 0, 0);
    for (;;) {}
}

__attribute__((noreturn, used)) void xb_cachegen_c(int argc, char **argv)
{
    extern char _ebss[];
    // qemu maps only what the ELF holds: add the heap (rest of SRAM) and the rest of CCM
    const uintptr_t ram = ((uintptr_t)_ebss + 4095) & ~4095u, ccm = ((uintptr_t)_eccm + 4095) & ~4095u;
    if (ram < 0x20030000u) sys_call(SYS_MMAP2, (long)ram, (long)(0x20030000u - ram), 3, 0x32, -1, 0);
    if (ccm < 0x10010000u) sys_call(SYS_MMAP2, (long)ccm, (long)(0x10010000u - ccm), 3, 0x32, -1, 0);
    q_argc = argc;
    q_argv = argv;
    q_stack_top = (uintptr_t)_estack;
    if (argc == 6 && !strcmp(argv[5], "probe")) {
        q_stack_top = 0x10050000u;
        sys_call(SYS_MMAP2, 0x10010000, 0x40000, 3, 0x32, -1, 0);
    }
    __asm volatile("mov sp, %0 \n b q_on_ccm_stack \n" : : "r"(q_stack_top));
    for (;;) {}
}
