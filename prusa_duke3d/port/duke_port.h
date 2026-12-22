// prusa_duke3d: what the engine port (port/duke_port.c) needs from the platform:
// port/host_main.c on a PC, port/xb_main.c on the printer.
#ifndef DUKE_PORT_H
#define DUKE_PORT_H
#include <stdint.h>

// next-hack's gamepad keys: engine/game/keyboard.c makes them PC keys, engine/game/_functio.h
// binds those (BOARD_THEGAMEPAD_ARDUINONANOMATTER). In a level / in the menus:
enum {
    XK_CROUCH = 0x0001,     // Z: crouch
    XK_JUMP = 0x0002,       // A: jump
    XK_ESC = 0x0004,        // Escape: menu / back
    XK_CONSOLE = 0x0008,    // `: console
    XK_DOWN = 0x0010,       // down arrow: walk backward / menu down
    XK_LEFT = 0x0020,       // left arrow: strafe left
    XK_UP = 0x0040,         // up arrow: walk forward / menu up
    XK_RIGHT = 0x0080,      // right arrow: strafe right
    XK_FIRE = 0x0100,       // right Ctrl: fire
    XK_RUN = 0x0200,        // left Shift: run
    XK_ENTER = 0x0400,      // Enter: use the inventory item / menu select
    XK_INVNEXT = 0x0800,    // ]: next inventory item
    XK_MAP = 0x1000,        // Tab: map
    XK_USE = 0x2000,        // Space: open / use
    XK_NEXTWEAPON = 0x4000, // ': next weapon
    XK_PREVWEAPON = 0x8000, // ;: previous weapon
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
// 320 x rows of 8-bit pixels; pal: 256 x B, G, R as the display takes them, 8 bits each (6 used)
void xb_frame(const uint8_t *fb, const uint8_t *pal, int rows);
// n of the picture's pixels as the printer sends them to the display. The tests' pictures
// (port/script.c) are made from these bytes, so they show what the display shows.
void xb_lcd_pixels(uint8_t *d, const uint8_t *s, const uint8_t *pal, int n);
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
int xb_weapon_ready(void);            // the game takes a weapon key now (cheatkeys(), sector.c)

// Scripted test runs (port/script.c) only, from the frame hook.
int xb_test_sectors(void);            // sectors of the running level, 0 outside a game
int xb_test_place(int sect, int ang); // put the player in sect, looking at ang (0-2047), god mode; 0: no room
void xb_test_end_level(void);         // as the level's exit button
void xb_test_die(void);               // the player's health to 0
void xb_test_give(void);              // a shotgun, as its pickup
uint32_t xb_test_inflates(void);      // pack blocks inflated so far
int xb_test_angle(void);              // the player's angle (0-2047)
int xb_test_weapon(void);             // the player's weapon (0 = kick, 1 = pistol, ...)
int xb_test_ammo(void);               // ammo of that weapon
int xb_test_air(void);                // 1: the player is in the air (jumping, falling)
#endif
