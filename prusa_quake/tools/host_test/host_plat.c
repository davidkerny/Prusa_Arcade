/*
 prusa_quake PC test: the platform's data and flash calls on a PC.
 - plat_data_read: the converted pak file (as the USB stick on the printer);
 - the flash cache region: RAM with the printer's sector layout from FLASH_REGION_START
   (env QHOST_REGION, hex; default 0x080C0000 = the first free sector after a 640 KB
   firmware) to the end of the 2 MB flash; programming only erased words, as the hardware.
   It starts filled with 0x00 (not erased), so the first start erases it, as on a printer
   that ran the official firmware before.
 - the NVM window (settings, savegames): a file in the working directory.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "plat.h"
#include "host_plat.h"
#include "extMemoryWin32.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>

static FILE *pak;
static uint32_t pak_size;

// STM32F427 2 MB: sectors 0-3 16K, 4 64K, 5-11 128K, 12-15 16K, 16 64K, 17-23 128K
static const uint32_t sector_kb[24] = {16, 16, 16, 16, 64, 128, 128, 128, 128, 128, 128, 128,
                                       16, 16, 16, 16, 64, 128, 128, 128, 128, 128, 128, 128};
static pflash_sector_t sectors[24];
static int nsectors;
static uint8_t *region;

uint32_t host_pak_open(const char *path)
{
    // Nothing may be mapped at the NVM window and at the "external" pak addresses: reserve.
    if (mmap((void *) NVM_BASE, NVM_SIZE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0)
        != (void *) NVM_BASE)
        plat_fatal("cannot reserve the NVM window");
    pak = fopen(path, "rb");
    if (!pak)
        plat_fatal("cannot open the pak");
    fseek(pak, 0, SEEK_END);
    pak_size = ftell(pak);
    if (mmap((void *) EXT_BASE, pak_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0)
        != (void *) EXT_BASE)
        plat_fatal("cannot reserve the external address range");
    // flash region
    const char *e = getenv("QHOST_REGION");
    uint32_t start = e ? strtoul(e, 0, 16) : 0x080C0000u, addr = 0x08000000u, total = 0;
    for (int i = 0; i < 24; i++)
    {
        if (addr >= start)
            total += sector_kb[i] * 1024;
        addr += sector_kb[i] * 1024;
    }
    region = malloc(total);
    memset(region, 0x00, total);
    addr = 0x08000000u;
    uint32_t pos = 0;
    for (int i = 0; i < 24; i++)
    {
        if (addr >= start)
        {
            sectors[nsectors].base = region + pos;
            sectors[nsectors].num = i;
            sectors[nsectors++].size = sector_kb[i] * 1024;
            pos += sector_kb[i] * 1024;
        }
        addr += sector_kb[i] * 1024;
    }
    printf("flash region %u KB from 0x%08x\n", total / 1024, start);
    return pak_size;
}

int plat_data_read(uint32_t off, void *dst, uint32_t len)
{
    host_usb_bytes += len;
    if (fseek(pak, off, SEEK_SET) || fread(dst, 1, len, pak) != len)
        return -1;
    return 0;
}

int plat_flash_sectors(const pflash_sector_t **s)
{
    *s = sectors;
    return nsectors;
}

void plat_flash_erase(int i)
{
    memset(sectors[i].base, 0xFF, sectors[i].size);
}

void plat_flash_program(uint8_t *dst, const uint8_t *src, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++)
    {
        if (dst[i] != 0xFF)
            plat_fatal("flash: programming a word that is not erased");
        dst[i] = src[i];
    }
}

void plat_flash_invalidate(void)
{
    memset(region, 0, 16);
}

// --- NVM (settings, savegames): a file in the working directory --------------------------
static FILE *nvm_file(void)
{
    static FILE *f;
    if (!f)
    {
        f = fopen("nvm.bin", "r+b");
        if (!f)
            f = fopen("nvm.bin", "w+b");
    }
    return f;
}

void port_nvm_read(uint32_t offset, void *dest, unsigned length)
{
    FILE *f = nvm_file();
    memset(dest, 0xFF, length);
    fseek(f, offset, SEEK_SET);
    fread(dest, 1, length, f);
}

void port_nvm_write(uint32_t offset, const void *src, unsigned length)
{
    FILE *f = nvm_file();
    fseek(f, offset, SEEK_SET);
    fwrite(src, 1, length, f);
    fflush(f);
}

void port_nvm_erase(uint32_t offset, unsigned length)
{
    static uint8_t ff[4096];
    memset(ff, 0xFF, sizeof ff);
    for (unsigned done = 0; done < length; done += sizeof ff)
        port_nvm_write(offset + done, ff, length - done < sizeof ff ? length - done : sizeof ff);
}

void plat_beep(const uint8_t *seq, unsigned len, int id)
{
    if (len)
        printf("beep %d\n", id);
}

uint64_t host_usb_bytes;
