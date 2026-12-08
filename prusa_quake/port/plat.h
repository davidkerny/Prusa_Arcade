// prusa_quake: what the engine glue (port/sys_port.c) needs from a platform:
// the xBuddy board (port/xbuddy/) or the PC test (tools/host_test/).
#pragma once
#include <stdint.h>

// time since start, microseconds
uint32_t plat_time_us(void);

// The finished frame: 320 x 152 rows of the 3D view, and (bottom != 0) the 48 status bar rows,
// as 8-bit palette indices; pal = 256 x RGB (the engine's current palette with flashes).
void plat_present(const uint8_t *view, const uint8_t *bottom, const uint8_t *pal);

// Input since the last call: key events go to plat_key_cb (Quake key codes, down 1/0);
// analog movement adds to *forward, *side (-1..1 each) and *yaw (degrees to turn).
typedef void (*plat_key_cb)(int key, int down);
void plat_input(plat_key_cb cb, float *forward, float *side, float *yaw);

// Fatal error: show it, stop.
void plat_fatal(const char *msg) __attribute__((noreturn));
// Quit from the menu
void plat_quit(void) __attribute__((noreturn));
// Log line (no newline needed)
void plat_log(const char *msg);

// Game data: the converted pak. Returns a pointer to the file's bytes (readable memory,
// stays valid until plat_level_reset) or 0 if missing.
const uint8_t *plat_pak_file(const char *name, unsigned *size);
// A new level starts loading: the per-level data area may be reused.
void plat_level_reset(const char *mapname);

// Beeper: a tone sequence in Doom's PC speaker format (u16 0, u16 count, one tone index per
// 1/140 s); 0/0 = stop. id = the effect (for logs).
void plat_beep(const uint8_t *seq, unsigned len, int id);
