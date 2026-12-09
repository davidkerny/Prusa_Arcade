/*
 prusa_quake: the only xFLASH writer (see xflash.h, SAFETY.md). Every erase and program checks
 addr >= XF_MIN (0x43000: crash dump, error message and power-panic blocks 0-66 are never
 written) and addr + len <= XF_END. Copyright (C) 2026 prusa_quake. GPL v3.
 */
#include "xflash.h"
#include "xflash_hal.h"
#include <stddef.h>

static int ok;   // W25Q64 seen

static void cmd_addr(uint8_t cmd, uint32_t addr)
{
    xfh_cs(1);
    xfh_xfer(cmd);
    xfh_xfer((uint8_t) (addr >> 16));
    xfh_xfer((uint8_t) (addr >> 8));
    xfh_xfer((uint8_t) addr);
}

static int wait_ready(uint32_t ms)
{
    const uint32_t t0 = xfh_ms();
    for (;;)
    {
        xfh_cs(1);
        xfh_xfer(0x05);   // status register 1
        const uint8_t s = xfh_xfer(0xFF);
        xfh_cs(0);
        if (!(s & 1))
            return 0;
        xfh_kick();
        if (xfh_ms() - t0 > ms)
            return -2;
    }
}

static void write_enable(void)
{
    xfh_cs(1);
    xfh_xfer(0x06);
    xfh_cs(0);
}

int xf_init(uint8_t id90[2], uint8_t id9f[3])
{
    ok = 0;
    xfh_init();
    if (wait_ready(500))
        return -1;
    cmd_addr(0x90, 0);
    id90[0] = xfh_xfer(0xFF);
    id90[1] = xfh_xfer(0xFF);
    xfh_cs(0);
    xfh_cs(1);
    xfh_xfer(0x9F);
    for (int i = 0; i < 3; i++)
        id9f[i] = xfh_xfer(0xFF);
    xfh_cs(0);
    ok = id90[0] == 0xEF && id90[1] == 0x16 && id9f[0] == 0xEF && id9f[1] == 0x40 && id9f[2] == 0x17;
    return ok ? 0 : -1;
}

static int in_fs(uint32_t addr, uint32_t len)
{
    return ok && len && addr >= XF_MIN && addr < XF_END && len <= XF_END - addr;
}

int xf_read(uint32_t addr, void *dst, uint32_t len)
{
    if (!ok || !len || addr >= XF_END || len > XF_END - addr)
        return -1;
    uint8_t *d = dst;
    cmd_addr(0x03, addr);
    while (len--)
        *d++ = xfh_xfer(0xFF);
    xfh_cs(0);
    return 0;
}

int xf_program(uint32_t addr, const void *src, uint32_t len)
{
    if (!in_fs(addr, len))
        return -1;
    const uint8_t *s = src;
    while (len)
    {
        uint32_t n = 256 - (addr & 255);   // never across a 256-byte page
        if (n > len)
            n = len;
        write_enable();
        cmd_addr(0x02, addr);
        for (uint32_t i = 0; i < n; i++)
            xfh_xfer(s[i]);
        xfh_cs(0);
        if (wait_ready(10))
            return -2;
        addr += n;
        s += n;
        len -= n;
    }
    return 0;
}

int xf_erase4k(uint32_t addr)
{
    if (!in_fs(addr, 4096) || (addr & 4095))
        return -1;
    write_enable();
    cmd_addr(0x20, addr);   // 4 KB sector erase, the only erase used
    xfh_cs(0);
    return wait_ready(1000);
}
