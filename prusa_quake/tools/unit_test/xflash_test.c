// PC unit test of port/xbuddy/xflash.c, the only xFLASH writer, with a mock SPI bus that
// decodes every command frame:
//   - before xf_init / with wrong chip IDs nothing is written or erased;
//   - erase/program below 0x43000 (crash dump, error message, power panic: blocks 0-66),
//     at/after 8 MB, across the end, misaligned erase: refused, no frame on the bus;
//   - only commands 0x90 0x9F 0x05 0x06 0x03 0x02 0x20 ever reach the chip (no 32/64 KB or
//     chip erase, no status register write); every 0x02/0x20 address is inside the fs and a
//     page program never crosses a 256-byte page.
//   make unit-test
#include <stdio.h>
#include <string.h>
#include "xflash.h"
#include "xflash_hal.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static uint8_t id90[2] = {0xEF, 0x16}, id9f[3] = {0xEF, 0x40, 0x17};
static int sel, nbyte, bad_cmds, writes, erases;
static uint8_t cmd;
static uint32_t addr, lo = 0xFFFFFFFFu, hi;

void xfh_init(void) {}
void xfh_kick(void) {}
uint32_t xfh_ms(void) { return 0; }
void xfh_cs(int low)
{
    if (!low && sel && (cmd == 0x02 || cmd == 0x20) && nbyte >= 4)
    {
        uint32_t end = cmd == 0x20 ? addr + 4096 : addr + (uint32_t) (nbyte - 4);
        if (cmd == 0x02)
        {
            writes++;
            CHECK((addr >> 8) == ((end - 1) >> 8), "page program crosses a page at %06x len %d", addr, nbyte - 4);
        }
        else
            erases++;
        if (addr < lo) lo = addr;
        if (end > hi) hi = end;
    }
    sel = low;
    nbyte = 0;
}
uint8_t xfh_xfer(uint8_t out)
{
    int n = nbyte++;
    if (n == 0)
    {
        cmd = out;
        addr = 0;
        if (!strchr("\x90\x9f\x05\x06\x03\x02\x20", out) || !out)
            bad_cmds++;
        return 0xFF;
    }
    if ((cmd == 0x02 || cmd == 0x20 || cmd == 0x03 || cmd == 0x90) && n <= 3)
    {
        addr = (addr << 8) | out;
        return 0xFF;
    }
    if (cmd == 0x90) return id90[(n - 4) & 1];
    if (cmd == 0x9F) return id9f[(n - 1) % 3];
    if (cmd == 0x05) return 0;   // not busy
    return 0xA5;
}

static void reset(void) { writes = erases = 0; lo = 0xFFFFFFFFu; hi = 0; }

int main(void)
{
    uint8_t buf[600] = {0}, a[2], b[3];
    // not initialised
    CHECK(xf_program(0x100000, buf, 16) == -1 && xf_erase4k(0x100000) == -1, "writes before xf_init");
    // wrong IDs
    id90[1] = 0x13;
    CHECK(xf_init(a, b) == -1, "W25Q80 accepted");
    CHECK(xf_program(0x100000, buf, 16) == -1 && xf_erase4k(0x100000) == -1 && writes + erases == 0, "writes with wrong ID");
    id90[1] = 0x16; id9f[2] = 0x18;
    CHECK(xf_init(a, b) == -1, "JEDEC EF4018 accepted");
    id9f[2] = 0x17;
    CHECK(xf_init(a, b) == 0 && a[0] == 0xEF && a[1] == 0x16, "W25Q64 refused");
    // boundaries
    reset();
    for (uint32_t x = 0; x < 0x43000; x += 0x1000)
        CHECK(xf_erase4k(x) == -1 && xf_program(x, buf, 4) == -1, "block %u accepted", x >> 12);
    CHECK(xf_program(0x42FFF, buf, 2) == -1, "program across 0x43000");
    CHECK(xf_program(0x7FFFFF, buf, 2) == -1, "program across 8 MB");
    CHECK(xf_program(0x800000, buf, 1) == -1 && xf_erase4k(0x800000) == -1, "8 MB accepted");
    CHECK(xf_program(0xFFFFFFF0u, buf, 32) == -1, "address overflow");
    CHECK(xf_erase4k(0x43001) == -1, "misaligned erase");
    CHECK(xf_program(0x50000, buf, 0) == -1, "empty program");
    CHECK(writes + erases == 0, "refused calls reached the bus (%d, %d)", writes, erases);
    // allowed
    CHECK(xf_erase4k(0x43000) == 0 && xf_erase4k(0x7FF000) == 0, "fs erase refused");
    CHECK(xf_program(0x430F0, buf, 600) == 0, "fs program refused");
    CHECK(xf_program(0x7FFF00, buf, 256) == 0, "last page refused");
    CHECK(lo >= 0x43000 && hi <= 0x800000, "bus saw %06x-%06x", lo, hi);
    CHECK(erases == 2 && writes == 5, "erases %d writes %d", erases, writes);
    CHECK(xf_read(0, buf, 16) == 0, "read refused");
    CHECK(bad_cmds == 0, "%d other commands on the bus", bad_cmds);
    if (failures)
        return printf("%d failures\n", failures), 1;
    printf("OK: xFLASH driver: erase/program only 0x043000-0x7FFFFF, 4 KB erase + page program only, refuses without W25Q64\n");
    return 0;
}
