// prusa_quake: game data cache (port/pcache.c). GPL v2 or later.
#pragma once
#include <stdint.h>

#define EXT_BASE 0x90000000u
#define PCACHE_ENGINE_FLOOR (32 * 1024)   // level flash kept free for the engine (not for pak copies)   // "external" address of pak offset 0 (nothing mapped there)

#ifndef PCACHE_BUF_SECTION
#define PCACHE_BUF_SECTION
#endif

typedef struct
{
    uint32_t levels, erases, conflicts, no_space, no_ranges, max_ranges, not_resident;
    uint32_t programmed, resident_bytes, usb_bytes, usb_reads;
    uint32_t misses, miss_bytes;     // stick reads while playing (should stay 0)
    uint32_t models_loaded, models_streamed, models_skipped, model_bytes;
    uint32_t engine_common, pak_common;  // bytes used in the common zones
    uint32_t x_bytes;        // level data in the xFLASH file
    uint32_t play_fetches;   // stick reads (1 KB blocks or longer) while playing, this level
    uint32_t need_models, need_frames, need_skins, need_tex, need_light;   // level: what all-resident would take
} pcache_stats_t;
extern pcache_stats_t pcache_stats;

// flash sectors of the cache region, ascending and contiguous
typedef struct { uint8_t *base; uint32_t size; int num; } pflash_sector_t;   // num: STM32 sector 0..23

void pcache_init(uint32_t pak_size, const char *version);
void pcache_set_common(void);
void pcache_level_reset(void);
void pcache_playing(int on);
void pcache_level_loaded(void);
int pcache_level_free(void);

void pcache_read(uint32_t off, void *dst, uint32_t len);
const uint8_t *pcache_flash_ptr(uint32_t off, uint32_t len);
// common: 0 = level zone above the engine floor, 1 = common zone (boot only), 2 = level zone,
// small and needed every frame (may use the engine floor)
int pcache_make_resident(uint32_t off, uint32_t len, int common);
// A read of [off, off + len) while playing is not resident; the policy may make it resident (0).
int port_data_miss(uint32_t off, uint32_t len);
int pcache_file_of(uint32_t off, uint32_t *start, uint32_t *len);
uint32_t pcache_find_file(const char *name, uint32_t *len);   // 0xFFFFFFFF = none

uint8_t *pcache_engine_alloc(uint32_t size);
uint8_t *pcache_engine_ptr(void);
int pcache_engine_free(void);
int pcache_engine_used(void);
void pcache_engine_write(uint8_t *dst, const void *src, uint32_t len);

// stick reads, flash copies for the xFLASH cache policy (port/data_port.c)
void pcache_stick_read(uint32_t off, void *dst, uint32_t len);
const void *pcache_store(const void *src, uint32_t len);
void pcache_plan_x(uint32_t off, uint32_t len, uint32_t limit);
int pcache_commit_x(void *scratch, uint32_t *off_len, int max_items, uint32_t key);
