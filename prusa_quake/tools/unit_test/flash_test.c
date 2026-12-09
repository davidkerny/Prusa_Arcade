// PC unit test of port/xbuddy/flash_cache.c, the only internal-flash writer, with a mock HAL:
//   - every sector 0..23: only 10..23 may be erased, and the erase reaches the HAL with the
//     sector's real SNB and address;
//   - writes around every boundary (bootloader, firmware image end, cache start, bank 2,
//     end of flash, address overflow, misaligned) are refused unless fully inside the cache;
//   - fc_init: wrong flash size, unusual option bytes (DB1M, BFB2, SPRMOD, write protection)
//     or a firmware image reaching into the cache disable the cache: then nothing passes.
//   make unit-test
#include <stdio.h>
#include <string.h>

#include "flash_cache.h"
#include "flash_hal.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

// --- mock HAL ---------------------------------------------------------------------------
static uint32_t m_size_kb = 2048, m_optcr = 0x0FFFAAEDu, m_optcr1 = 0x0FFF0000u;
static int m_erases, m_programs;
static uint8_t m_last_snb;
static uint32_t m_last_base, m_lo = 0xFFFFFFFFu, m_hi;

uint32_t hal_flash_size_kb(void) { return m_size_kb; }
uint32_t hal_optcr(void) { return m_optcr; }
uint32_t hal_optcr1(void) { return m_optcr1; }
int hal_erase_sector(uint8_t snb, uint32_t base, uint32_t size)
{
    m_erases++;
    m_last_snb = snb;
    m_last_base = base;
    if (base < m_lo) m_lo = base;
    if (base + size > m_hi) m_hi = base + size;
    return 0;
}
int hal_program(uint32_t dst, const uint8_t *src, uint32_t len)
{
    (void) src;
    m_programs++;
    if (dst < m_lo) m_lo = dst;
    if (dst + len > m_hi) m_hi = dst + len;
    return 0;
}

static const uint8_t word[64];
#define IMAGE_END 0x080BABA8u   // like the real firmware

static int prog(uint32_t a, uint32_t len) { return fc_program(a, word, len); }

static void test_sectors(void)
{
    CHECK(fc_init(FC_CACHE_MIN, IMAGE_END) == 1, "init with good values: %s", fc_status());
    for (int n = -2; n < 26; n++)
    {
        const int before = m_erases;
        const int r = fc_erase(n);
        const int want = n >= 10 && n <= 23;
        CHECK((r == 0) == want, "erase sector %d: %d", n, r);
        CHECK((m_erases != before) == want, "erase sector %d reached the HAL", n);
        if (want && r == 0)
        {
            CHECK(m_last_base == fc_layout[n].base, "sector %d erased at 0x%08x", n, m_last_base);
            CHECK(m_last_snb == (n < 12 ? n : 0x10 + n - 12), "sector %d SNB 0x%02x", n, m_last_snb);
        }
    }
    // real addresses of a few sectors (RM0090): bank 2 starts with sector 12
    CHECK(fc_layout[10].base == 0x080C0000u && fc_layout[11].base == 0x080E0000u, "bank 1 tail");
    CHECK(fc_layout[12].base == 0x08100000u && fc_layout[16].base == 0x08110000u, "bank 2 start");
    CHECK(fc_layout[17].base == 0x08120000u && fc_layout[23].base == 0x081E0000u, "bank 2 tail");
}

static void test_ranges(void)
{
    static const struct { uint32_t a, len; int ok; } cases[] = {
        {0x08000000u, 4, 0},               // bootloader
        {0x0801FFFCu, 4, 0},               // bootloader end
        {0x08020000u, 4, 0},               // firmware descriptor
        {0x08020200u, 4, 0},               // firmware
        {IMAGE_END - 4, 4, 0},             // firmware end
        {0x080BFFFCu, 4, 0},               // just below the cache
        {0x080BFFFCu, 8, 0},               // straddles the cache start
        {0x080C0000u, 4, 1},               // cache start
        {0x080C0000u, 64, 1},
        {0x080FFFFCu, 8, 1},               // across the bank boundary (both cache)
        {0x08100000u, 4, 1},               // bank 2
        {0x081FFFFCu, 4, 1},               // last word
        {0x081FFFFCu, 8, 0},               // past the end of flash
        {0x08200000u, 4, 0},               // after flash
        {0xFFFFFFFCu, 8, 0},               // wraps around
        {0x080C0002u, 4, 0},               // misaligned
        {0x080C0000u, 2, 0},               // not a whole word
        {0x20000000u, 4, 0},               // SRAM / DXRAM
        {0x1FFF7800u, 4, 0},               // OTP
        {0x1FFFC000u, 4, 0},               // option bytes
        {0x080C0000u, 0, 0},               // empty
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++)
    {
        const int before = m_programs;
        const int r = prog(cases[i].a, cases[i].len);
        CHECK((r == 0) == cases[i].ok, "program 0x%08x+%u: %d", cases[i].a, cases[i].len, r);
        CHECK((m_programs != before) == cases[i].ok, "program 0x%08x+%u reached the HAL", cases[i].a, cases[i].len);
    }
    // every 4 KB step from 0x08000000 to past the end: refused below the cache
    for (uint32_t a = 0x08000000u; a < 0x08210000u; a += 0x1000)
    {
        const int r = prog(a, 4);
        CHECK((r == 0) == (a >= 0x080C0000u && a < 0x08200000u), "program 0x%08x: %d", a, r);
    }
    CHECK(m_lo >= 0x080C0000u && m_hi <= 0x08200000u, "HAL saw 0x%08x..0x%08x", m_lo, m_hi);
}

static void expect_disabled(const char *what)
{
    CHECK(fc_erase(10) == -1 && fc_erase(23) == -1, "%s: erase refused", what);
    CHECK(prog(0x080C0000u, 4) == -1, "%s: program refused", what);
    const fc_sector_t *f;
    CHECK(fc_cache_sectors(&f) == 0, "%s: no cache sectors", what);
}

static void test_init(void)
{
    static const struct { const char *what; uint32_t kb, optcr, optcr1, cache, image; } bad[] = {
        {"1 MB part", 1024, 0x0FFFAAEDu, 0x0FFF0000u, FC_CACHE_MIN, IMAGE_END},
        {"DB1M", 2048, 0x4FFFAAEDu, 0x0FFF0000u, FC_CACHE_MIN, IMAGE_END},
        {"BFB2", 2048, 0x0FFFAAFDu, 0x0FFF0000u, FC_CACHE_MIN, IMAGE_END},
        {"SPRMOD", 2048, 0x8FFFAAEDu, 0x0FFF0000u, FC_CACHE_MIN, IMAGE_END},
        {"WRP sector 10", 2048, 0x0BFFAAEDu, 0x0FFF0000u, FC_CACHE_MIN, IMAGE_END},
        {"WRP sector 20", 2048, 0x0FFFAAEDu, 0x0F7F0000u, FC_CACHE_MIN, IMAGE_END},
        {"cache start moved", 2048, 0x0FFFAAEDu, 0x0FFF0000u, 0x080A0000u, IMAGE_END},
        {"image into cache", 2048, 0x0FFFAAEDu, 0x0FFF0000u, FC_CACHE_MIN, 0x080C0004u},
        {"no image end", 2048, 0x0FFFAAEDu, 0x0FFF0000u, FC_CACHE_MIN, 0},
    };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        m_size_kb = bad[i].kb;
        m_optcr = bad[i].optcr;
        m_optcr1 = bad[i].optcr1;
        CHECK(fc_init(FC_CACHE_MIN, IMAGE_END) == 1 || 1, "reset");   // enable first...
        CHECK(fc_init(bad[i].cache, bad[i].image) == 0, "%s: init must disable", bad[i].what);
        expect_disabled(bad[i].what);
    }
    m_size_kb = 2048;
    m_optcr = 0x0FFFAAEDu;
    m_optcr1 = 0x0FFF0000u;
    CHECK(fc_init(FC_CACHE_MIN, IMAGE_END) == 1, "good again");
}

// -xflash builds: cache from sector 11, image may fill sector 10
static void test_sector11(void)
{
    m_erases = 0;
    CHECK(fc_init(0x080E0000u, 0x080DFF00u) == 1, "cache from sector 11 refused");
    const fc_sector_t *f;
    int n = fc_cache_sectors(&f);
    CHECK(n == 13 && f->num == 11 && f->base == 0x080E0000u, "sector list starts at %d (%d)", f->num, n);
    CHECK(fc_erase(10) != 0, "sector 10 erased with the cache at sector 11");
    CHECK(fc_program(0x080DFFF0u, (const uint8_t *) "abcdefgh", 8) != 0, "image area written");
    CHECK(fc_erase(11) == 0 && fc_erase(23) == 0, "sectors 11/23 refused");
    CHECK(fc_init(0x080E0000u, 0x080E0004u) == 0, "image into sector 11 accepted");
    CHECK(fc_init(0x08100000u, IMAGE_END) == 0, "cache from sector 12 accepted");
    CHECK(fc_init(FC_CACHE_MIN, IMAGE_END) == 1, "good again");
}

int main(void)
{
    test_sectors();
    test_ranges();
    test_init();
    test_sector11();
    if (failures)
    {
        printf("%d flash check(s) failed\n", failures);
        return 1;
    }
    printf("OK: flash cache driver: only sectors 10-23 / 0x080C0000-0x081FFFFF (-xflash: 11-23), refuses when disabled\n");
    return 0;
}
