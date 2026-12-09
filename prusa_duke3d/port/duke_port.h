// prusa_duke3d: what the engine port (port/duke_port.c) needs from the platform:
// port/host_main.c on a PC, port/xb_main.c on the printer.
#ifndef DUKE_PORT_H
#define DUKE_PORT_H
#include <stdint.h>

// next-hack's gamepad keys (engine/game/keyboard.c, BOARD_THEGAMEPAD_ARDUINONANOMATTER)
enum {
    XK_CROUCH = 0x0001, XK_JUMP = 0x0002, XK_ESC = 0x0004, XK_CONSOLE = 0x0008,
    XK_DOWN = 0x0010, XK_LEFT = 0x0020, XK_UP = 0x0040, XK_RIGHT = 0x0080,
    XK_FIRE = 0x0100, XK_RUN = 0x0200, XK_ENTER = 0x0400, XK_NEXTWEAPON = 0x0800,
    XK_MAP = 0x1000, XK_USE = 0x2000, XK_QUOTE = 0x4000, XK_SEMICOLON = 0x8000,
};

// Big CPU-only buffers: CCM on the printer (no DMA there), plain .bss on a PC.
#ifdef XB_HOST
#define XB_CCM
#else
#define XB_CCM __attribute__((section(".ccm")))
#endif

// Data pack (tools/duke_pack.py), see port/duke_port.c for the layout.
#define XB_PACK_MAGIC "DN3DPAK3"

uint32_t xb_time_us(void);
void xb_wait_ms(uint32_t ms);
uint16_t xb_keys(void);
// turn: the knob since the last call (65536 = 360 degrees, + = left), taken by the call;
// move, strafe: engine axis values (0 for now). Read once per game tic.
void xb_analog(int32_t *turn, int32_t *move, int32_t *strafe);
// 320 x rows of 8-bit pixels; pal: 256 x R, G, B with 8 bits each (6 used, as the display)
void xb_frame(const uint8_t *fb, const uint8_t *pal, int rows);
void xb_sound(int num, int distance);                               // a digitized sound would start
void xb_error(const char *msg) __attribute__((noreturn));
void xb_quit(void) __attribute__((noreturn));                        // the menu's Quit

// Set up by the platform before dn3dmain().
// pack: the whole data pack. flash/flash_size: next-hack's "internal flash" cache. record=1:
// the stores write it (host test, tools/cachegen); 0: they must find exactly the same bytes
// there (the printer: the image comes in the pack, flash is never written).
void xb_port_init(const uint8_t *pack, uint8_t *flash, uint32_t flash_size, int record);
uint32_t xb_flash_used(void);
int xb_in_menu(void);                 // a menu is open or no game runs

// Scripted test runs (port/script.c) only, from the frame hook.
int xb_test_sectors(void);            // sectors of the running level, 0 outside a game
int xb_test_place(int sect, int ang); // put the player in sect, looking at ang (0-2047), god mode; 0: no room
void xb_test_end_level(void);         // as the level's exit button
void xb_test_die(void);               // the player's health to 0
uint32_t xb_test_inflates(void);      // pack blocks inflated so far
int xb_test_angle(void);              // the player's angle (0-2047)
#endif
