/*
 prusa_quake: THE ONLY CODE THAT ERASES OR PROGRAMS INTERNAL FLASH (the game data cache).

 Every erase and program goes through fc_erase() / fc_program() (the choke point), which
 refuse anything outside the cache region:
   - the sector must be in allowed_sectors[] (a fixed list) AND in the layout table below
     (real addresses of the STM32F427 2 MB dual-bank layout, no address arithmetic by
     division), and the two must agree;
   - the whole sector / write must lie at or above __cache_start (linker), at or above the
     end of this firmware's image (linker symbol, checked at run time) and below 0x08200000;
   - fc_init() must have passed: flash size register = 2048 KB, option bytes as expected
     (dual bank on, DB1M = 0, boot from bank 1, no write protection on our sectors, PCROP
     off). Anything unexpected disables the cache: no erase, no program, ever.
 Never touched: option bytes (only FLASH_OPTCR/OPTCR1 are READ), OTP, write protection,
 sectors 0-9 (bootloader 0-4, this firmware 5-9).
 The register access is in flash_hal_stm32.c (on the PC unit test: a mock).
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "flash_cache.h"
#include "flash_hal.h"
#include <stddef.h>

#define FLASH_BASE_ADDR 0x08000000u
#define FLASH_END_ADDR  0x08200000u   // 2 MB

// STM32F42x/43x, 2 MB, dual bank (RM0090 3.4, table 6): sector number, SNB field value,
// start address, size. Bank 2 starts at 0x08100000 with sector 12 (SNB 0b10000).
const fc_sector_t fc_layout[24] = {
    {0, 0x00, 0x08000000u, 16 * 1024},  {1, 0x01, 0x08004000u, 16 * 1024},
    {2, 0x02, 0x08008000u, 16 * 1024},  {3, 0x03, 0x0800C000u, 16 * 1024},
    {4, 0x04, 0x08010000u, 64 * 1024},  {5, 0x05, 0x08020000u, 128 * 1024},
    {6, 0x06, 0x08040000u, 128 * 1024}, {7, 0x07, 0x08060000u, 128 * 1024},
    {8, 0x08, 0x08080000u, 128 * 1024}, {9, 0x09, 0x080A0000u, 128 * 1024},
    {10, 0x0A, 0x080C0000u, 128 * 1024}, {11, 0x0B, 0x080E0000u, 128 * 1024},
    {12, 0x10, 0x08100000u, 16 * 1024}, {13, 0x11, 0x08104000u, 16 * 1024},
    {14, 0x12, 0x08108000u, 16 * 1024}, {15, 0x13, 0x0810C000u, 16 * 1024},
    {16, 0x14, 0x08110000u, 64 * 1024}, {17, 0x15, 0x08120000u, 128 * 1024},
    {18, 0x16, 0x08140000u, 128 * 1024}, {19, 0x17, 0x08160000u, 128 * 1024},
    {20, 0x18, 0x08180000u, 128 * 1024}, {21, 0x19, 0x081A0000u, 128 * 1024},
    {22, 0x1A, 0x081C0000u, 128 * 1024}, {23, 0x1B, 0x081E0000u, 128 * 1024},
};

// The cache sectors, listed on their own (second, independent check).
static const uint8_t allowed_sectors[] = {10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};

static int enabled;
static const char *status = "not initialised";
static uint32_t lo_limit;   // max(__cache_start, image end)

const char *fc_status(void)
{
    return status;
}

static int disable(const char *why)
{
    enabled = 0;
    status = why;
    return 0;
}

static int is_allowed(int n)
{
    for (size_t i = 0; i < sizeof allowed_sectors; i++)
        if (allowed_sectors[i] == n)
            return 1;
    return 0;
}

// Range check for [a, a + len): 1 = inside the cache region.
int fc_range_ok(uint32_t a, uint32_t len)
{
    if (!enabled || len == 0)
        return 0;
    if (a < lo_limit || a < FC_CACHE_MIN || a >= FLASH_END_ADDR)
        return 0;
    if (len > FLASH_END_ADDR - a)   // no overflow: a < END here
        return 0;
    return 1;
}

int fc_init(uint32_t cache_start, uint32_t image_end)
{
    // the table itself: contiguous, starting at the flash base, bank 2 at 0x08100000
    uint32_t a = FLASH_BASE_ADDR;
    for (int i = 0; i < 24; i++)
    {
        if (fc_layout[i].num != i || fc_layout[i].base != a)
            return disable("flash layout table inconsistent");
        a += fc_layout[i].size;
    }
    if (a != FLASH_END_ADDR || fc_layout[12].base != 0x08100000u)
        return disable("flash layout table inconsistent");
    // linker symbols
    if (cache_start != FC_CACHE_MIN && cache_start != fc_layout[11].base)   // -xflash: sector 11
        return disable("cache start is not sector 10 or 11");
    if (image_end == 0 || image_end > cache_start)
        return disable("firmware image reaches into the cache region");
    // the chip
    if (hal_flash_size_kb() != 2048)
        return disable("flash size is not 2048 KB");
    const uint32_t optcr = hal_optcr(), optcr1 = hal_optcr1();
    if (optcr & (1u << 30))   // DB1M: only for 1 MB parts; 2 MB parts are always dual bank
        return disable("option bytes: DB1M set");
    if (optcr & (1u << 4))    // BFB2: boot from bank 2
        return disable("option bytes: BFB2 set");
    if (optcr & (1u << 31))   // SPRMOD: PCROP instead of write protection
        return disable("option bytes: SPRMOD set");
    if (((optcr >> 16) & 0xC00u) != 0xC00u)   // nWRP10, nWRP11 = 1: sectors 10, 11 writable
        return disable("option bytes: sector 10/11 write protected");
    if (((optcr1 >> 16) & 0xFFFu) != 0xFFFu)  // nWRP12..23
        return disable("option bytes: bank 2 write protected");
    lo_limit = cache_start > image_end ? cache_start : image_end;
    enabled = 1;
    status = "ok";
    return 1;
}

int fc_erase(int n)
{
    // check 1: the sector number against the fixed list and the table
    if (!enabled || n < 0 || n > 23 || !is_allowed(n) || fc_layout[n].num != n)
        return -1;
    // check 2: the sector's real address range against the region
    const uint32_t base = fc_layout[n].base, size = fc_layout[n].size;
    if (!fc_range_ok(base, size))
        return -1;
    if (hal_erase_sector(fc_layout[n].snb, base, size))
        return -2;
    return 0;
}

int fc_program(uint32_t dst, const uint8_t *src, uint32_t len)
{
    if (((dst | len) & 3) || !fc_range_ok(dst, len))
        return -1;
    // and the sectors it touches are all allowed ones
    for (int i = 0; i < 24; i++)
    {
        const uint32_t b = fc_layout[i].base, e = b + fc_layout[i].size;
        if (dst < e && dst + len > b && !is_allowed(i))
            return -1;
    }
    return hal_program(dst, src, len) ? -2 : 0;
}

// The cache sectors for port/pcache.c (empty when disabled).
int fc_cache_sectors(fc_sector_t const **first)
{
    if (!enabled)
        return 0;
    unsigned k = 0;   // the first allowed sector at or above the cache start / image end
    while (k < sizeof allowed_sectors && fc_layout[allowed_sectors[k]].base < lo_limit)
        k++;
    *first = &fc_layout[allowed_sectors[k]];
    return (int) (sizeof allowed_sectors - k);
}
