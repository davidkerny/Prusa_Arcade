/*
 prusa_quake PC test: the platform's data and flash calls on a PC.
 - plat_data_read: the converted pak file (as the USB stick on the printer);
 - the flash cache region: RAM with the printer's sector layout from FLASH_REGION_START
   (env QHOST_REGION, hex; default 0x080C0000 = the first free sector after a 640 KB
   firmware) to the end of the 2 MB flash; programming only erased words, as the hardware.
   It starts filled with 0x00 (not erased), so the first start erases it, as on a printer
   that ran the official firmware before.
 - env QHOST_FLASH=file: the region is loaded from / saved to that file (a printer that
   keeps its flash between starts); QHOST_CUT=n: power cut after n flash operations (each
   erase or programmed word; an erase is cut half way: half the sector keeps old data),
   exit code 3. QHOST_DIRT=n: n random words of the region set to random values first.
   QHOST_STUCK=n: the n-th programmed word does not change (plat_cache_heal: exit code 4).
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
static uint32_t region_size;
static long cut = -1;

static void flash_save(void)
{
    const char *f = getenv("QHOST_FLASH");
    FILE *o = f ? fopen(f, "wb") : 0;
    if (o)
    {
        fwrite(region, 1, region_size, o);
        fclose(o);
    }
}

static void flash_op(void)
{
    if (cut >= 0 && cut-- == 0)
    {
        printf("*** power cut\n");
        fflush(stdout);
        flash_save();
        _exit(3);
    }
}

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
    region_size = total;
    memset(region, 0x00, total);
    const char *f = getenv("QHOST_FLASH");
    FILE *in = f ? fopen(f, "rb") : 0;
    if (in)
    {
        if (fread(region, 1, total, in) != total)
            memset(region, 0x00, total);
        fclose(in);
    }
    if (f)
        atexit(flash_save);
    if (getenv("QHOST_CUT"))
        cut = strtol(getenv("QHOST_CUT"), 0, 0);
    if (getenv("QHOST_DIRT"))
    {
        srand(strtoul(getenv("QHOST_DIRT"), 0, 0));
        for (long n = strtol(getenv("QHOST_DIRT"), 0, 0); n > 0; n--)
            ((uint32_t *) region)[(unsigned) rand() % (total / 4)] = (uint32_t) rand() * 2654435761u;
    }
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
    if (cut == 0)
        memset(sectors[i].base, 0xFF, sectors[i].size / 2);   // cut half way
    flash_op();
    memset(sectors[i].base, 0xFF, sectors[i].size);
}

void plat_flash_program(uint8_t *dst, const uint8_t *src, uint32_t len)
{
    flash_op();
    static long stuck = -2;
    if (stuck == -2)
        stuck = getenv("QHOST_STUCK") ? strtol(getenv("QHOST_STUCK"), 0, 0) : -1;
    if (stuck >= 0 && stuck-- == 0)
        return;   // a write that does not stick
    for (uint32_t i = 0; i < len; i++)
    {
        if (dst[i] != 0xFF)
            plat_fatal("flash: programming a word that is not erased");
        dst[i] = src[i];
    }
}

void plat_cache_heal(const char *why)
{
    printf("*** cache heal: %s\n", why);   // the next start rebuilds (exit code 4)
    fflush(stdout);
    exit(4);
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

// --- xFLASH (QHOST_XFLASH=8 MB W25Q64 image, tools/host_test/mkxflash.c) ------------------
// Same rules as port/xbuddy/xflash.c: writes and erases only at 0x43000..0x7FFFFF, NOR
// programming (bits only cleared), 4 KB erase. Counts operations for the speed estimate.
#include <fcntl.h>
#include <unistd.h>
static uint8_t *xf;
uint32_t host_xf_reads, host_xf_read_bytes, host_xf_progs, host_xf_erases;
static void xf_cut_check(void)   // QHOST_XCUT=n: power cut at the n-th xFLASH write/erase
{
    static long n = -2;
    if (n == -2)
        n = getenv("QHOST_XCUT") ? strtol(getenv("QHOST_XCUT"), 0, 0) : -1;
    if (n >= 0 && n-- == 0)
    {
        printf("*** xFLASH power cut\n");
        fflush(stdout);
        msync(xf, 0x800000, MS_SYNC);
        _exit(3);
    }
}

int plat_xf_ids(uint8_t id90[2], uint8_t id9f[3])
{
    static int tried;
    if (!tried++ && getenv("QHOST_XFLASH"))
    {
        int fd = open(getenv("QHOST_XFLASH"), O_RDWR);
        if (fd >= 0 && lseek(fd, 0, SEEK_END) == 0x800000)
            xf = mmap(0, 0x800000, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (xf == MAP_FAILED)
            xf = 0;
    }
    const uint8_t a[2] = {0xEF, 0x16}, b[3] = {0xEF, 0x40, 0x17};
    memcpy(id90, xf ? a : (const uint8_t[2]) {0xFF, 0xFF}, 2);
    memcpy(id9f, xf ? b : (const uint8_t[3]) {0xFF, 0xFF, 0xFF}, 3);
    return xf ? 0 : -1;
}

int plat_xf_read(uint32_t addr, void *dst, uint32_t len)
{
    if (!xf || addr >= 0x800000 || len > 0x800000 - addr)
        return -1;
    host_xf_reads++;
    host_xf_read_bytes += len;
    memcpy(dst, xf + addr, len);
    return 0;
}

int plat_xf_program(uint32_t addr, const void *src, uint32_t len)
{
    if (!xf || addr < 0x43000 || addr >= 0x800000 || !len || len > 0x800000 - addr)
        plat_fatal("xFLASH: program outside the littlefs region");
    host_xf_progs++;
    xf_cut_check();
    static long ioerr = -2;   // QHOST_XIOERR=n: the n-th program fails (chip error)
    if (ioerr == -2)
        ioerr = getenv("QHOST_XIOERR") ? strtol(getenv("QHOST_XIOERR"), 0, 0) : -1;
    if (ioerr >= 0 && ioerr-- == 0)
        return -2;
    const uint8_t *s = src;
    for (uint32_t i = 0; i < len; i++)
        xf[addr + i] &= s[i];
    return 0;
}

int plat_xf_erase4k(uint32_t addr)
{
    if (!xf || addr < 0x43000 || addr >= 0x800000 || (addr & 4095))
        plat_fatal("xFLASH: erase outside the littlefs region");
    host_xf_erases++;
    xf_cut_check();
    memset(xf + addr, 0xFF, 4096);
    return 0;
}

void plat_xcache_error(const char *msg)
{
    printf("*** %s\n", msg);
}
