// prusa_quake: internal flash cache driver, the only flash writer (flash_cache.c).
#pragma once
#include <stdint.h>

#define FC_CACHE_MIN 0x080C0000u   // sector 10: the lowest address ever erased or programmed

typedef struct { int num; uint8_t snb; uint32_t base, size; } fc_sector_t;
extern const fc_sector_t fc_layout[24];

// Checks the chip and the linker symbols; 1 = cache usable, 0 = disabled (fc_status says why).
int fc_init(uint32_t cache_start, uint32_t image_end);
const char *fc_status(void);
int fc_range_ok(uint32_t addr, uint32_t len);
int fc_erase(int sector);                                      // 0 ok, -1 refused, -2 failed
int fc_program(uint32_t dst, const uint8_t *src, uint32_t len); // 0 ok, -1 refused, -2 failed
int fc_cache_sectors(fc_sector_t const **first);               // contiguous run in fc_layout
