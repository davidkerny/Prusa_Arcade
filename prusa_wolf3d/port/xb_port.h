// prusa_wolf3d: what the engine's port (port/*.c) needs from the machine it runs on.
// On the printer: port/board_glue.c (the shared board layer in ../platform). On a PC: the
// host test (tools/host_test/host.c), which runs the same engine and port files.
#ifndef XB_PORT_H
#define XB_PORT_H

#include <stdbool.h>
#include <stdint.h>

// The firmware version, from the file VERSION (the Makefile passes it).
#ifndef XB_VERSION
#define XB_VERSION "?"
#endif

// The packed game data (tools/wolf_data.py), in flash after the firmware.
const uint8_t *xb_pack(uint32_t *length);

// Send display pixels x..x+w-1, y..y+h-1 of the 8-bit frame buffer (pitch 480), each
// through pal666 (B | G << 8 | R << 16, the top 6 bits of each byte used).
void xb_present(const uint8_t *fb, const uint32_t *pal666, int x, int y, int w, int h);

// Milliseconds since start; wait (keeping the watchdog, the input and the sound going).
uint32_t xb_ticks_ms(void);
void xb_delay_ms(uint32_t ms);

// Input: port/in.c calls platform/xbuddy/input.c directly (the PC test links it too, with
// fake pins).

// The speaker (../platform/xbuddy/audio.h on the printer).
void xb_sfx(const uint8_t *dp, uint32_t len, int volume);
void xb_music_start(const uint8_t *midi, uint32_t len);
void xb_music_stop(void);
void xb_music_pause(bool paused);

// After each displayed game frame: the status LEDs (hit = red, a shot = yellow).
void xb_frame_done(bool in_level, int damagecount, bool muzzle_flash);

// Quit to the bootloader (flash firmware from USB); fatal error screen.
void xb_quit(void) __attribute__((noreturn));
void xb_fatal(const char *msg) __attribute__((noreturn));

// Touch screen present (the controls page shows the touch controls only then).
bool xb_has_touch(void);

// Log line (the error screen shows the last ones; the PC test prints them).
void xb_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
