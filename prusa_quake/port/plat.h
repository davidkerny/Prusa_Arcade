// prusa_quake: what the engine glue (port/*.c) needs from a platform:
// the xBuddy board (port/xbuddy/) or the PC test (tools/host_test/).
#pragma once
#include <stdint.h>
#include "pcache.h"
#define VIEW_ROWS 152   // = DRAW_BUFFER_HEIGHT (engine/quakedef.h)

// time since start, microseconds
uint32_t plat_time_us(void);

// The finished frame: 320 x VIEW_ROWS rows of the 3D view, and (bottom != 0) the 200 - VIEW_ROWS
// rows below (border, status bar),
// as 8-bit palette indices; pal = 256 x RGB (the engine's current palette with flashes).
void plat_present(const uint8_t *view, const uint8_t *bottom, const uint8_t *pal);

// Input since the last call: key events go to plat_key_cb (Quake key codes, down 1/0);
// analog movement sets *forward, *side (-1..1 each) and adds to *yaw (degrees to turn).
// Besides Quake key codes (keys.h) the callback takes PK_* actions (console commands).
typedef void (*plat_key_cb)(int key, int down);
enum { PK_BASE = 0x1000, PK_ATTACK = PK_BASE, PK_JUMP, PK_NEXTWEAPON };
int port_in_game(void);   // 0 = a menu or the console has the keys
void plat_input(plat_key_cb cb, float *forward, float *side, float *yaw);

// Fatal error: show it, stop.
void plat_fatal(const char *msg) __attribute__((noreturn));
// Quit from the menu
void plat_quit(void) __attribute__((noreturn));
// Log line
void plat_log(const char *msg);
// Progress of a long step (boot): breadcrumb for the next boot after a reset, status line.
void plat_step(const char *name, uint32_t progress);

// Beeper: a tone sequence in Doom's PC speaker format (u16 0, u16 count, one tone index per
// 1/140 s); 0/0 = stop. id = the effect (for logs).
void plat_beep(const uint8_t *seq, unsigned len, int id);

// Game data: the converted pak (on the USB stick). Read len bytes at off; 0 = ok.
int plat_data_read(uint32_t off, void *dst, uint32_t len);

// Internal flash cache region (port/pcache.c): its sectors, erase one, program words (dst
// erased), and mark the region invalid (rebuilt at the next start) after a write conflict.
int plat_flash_sectors(const pflash_sector_t **sectors);
void plat_flash_erase(int sector);
void plat_flash_program(uint8_t *dst, const uint8_t *src, uint32_t len);
// The flash cache is not what it should be (old data under a write, a write or erase that
// did not stick): erase it and start over (on the printer: restart, once; then the error
// screen). Does not return.
void plat_cache_heal(const char *why) __attribute__((noreturn));

// xFLASH (-xflash builds, PC test): port/xbuddy/xflash.c / tools/host_test/host_plat.c.
// The only xFLASH access; writes and erases only at 0x43000..0x7FFFFF (SAFETY.md).
int plat_xf_ids(uint8_t id90[2], uint8_t id9f[3]);   // 0: W25Q64 (EF 16 / EF 40 17)
int plat_xf_read(uint32_t addr, void *dst, uint32_t len);
int plat_xf_program(uint32_t addr, const void *src, uint32_t len);
int plat_xf_erase4k(uint32_t addr);
void plat_xcache_error(const char *msg);   // shown on screen, the game goes on without it

// --- port/data_port.c, called by the engine ---
// A new level starts loading: the per-level data area starts over.
void port_level_reset(const char *mapname);
// An alias model is about to be drawn: 0 = its data is in flash, draw it.
struct model_s;
int port_model_ready(struct model_s *m, void *paliashdr);
void port_models_preload(struct model_s **list, int n);
void port_level_ready(void);   // -xflash: first frame of a level

// Renderer peaks (PC test log, qdbg on the printer): for tuning NUMSTACKSURFACES / MAXSPANS.
typedef struct { int max_surfaces, max_spans, span_overflows; } port_render_stats_t;
extern port_render_stats_t port_render_stats;
