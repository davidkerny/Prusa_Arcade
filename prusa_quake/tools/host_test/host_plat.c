/*
 prusa_quake PC test: game data and NVM for the host build.
 The converted pak is read into one read-only mapping, so a write into game data crashes the
 test as it would fault... (flash is read-only on the printer too).
 Every file the engine asks for is logged per level ("file <level> <name> <size>"), which is
 what tools/level_sizes.py adds up.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "plat.h"
#include "host_plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "extMemoryWin32.h"

typedef struct { char name[56]; int32_t pos, len; } pakfile_t;
static const uint8_t *pak;
static const pakfile_t *dir;
static int nfiles;
static char level[64] = "boot";

void host_pak_open(const char *path)
{
    // Nothing may be mapped at the NVM window (engine/extMemoryWin32.h): reserve it.
    if (mmap((void *) NVM_BASE, NVM_SIZE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0)
        != (void *) NVM_BASE)
        plat_fatal("cannot reserve the NVM window");
    int fd = open(path, O_RDONLY);
    struct stat st;
    if (fd < 0 || fstat(fd, &st))
        plat_fatal("cannot open the pak");
    pak = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (pak == MAP_FAILED || memcmp(pak, "PACK", 4))
        plat_fatal("not a pak");
    int32_t ofs, len;
    memcpy(&ofs, pak + 4, 4);
    memcpy(&len, pak + 8, 4);
    dir = (const pakfile_t *) (pak + ofs);
    nfiles = len / sizeof(pakfile_t);
}

const uint8_t *plat_pak_file(const char *name, unsigned *size)
{
    for (int i = 0; i < nfiles; i++)
        if (!strcmp(dir[i].name, name))
        {
            *size = dir[i].len;
            printf("file %s %s %d\n", level, name, dir[i].len);
            return pak + dir[i].pos;
        }
    return 0;
}

void plat_level_reset(const char *mapname)
{
    snprintf(level, sizeof level, "%s", mapname);
    printf("level_reset %s\n", level);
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

void host_report_memory(void)
{
    extern int getZoneRemainingSize(void);
    extern int getInternalFlashRemaningSize(void);
    printf("mem zone_free %d flash_free %d\n", getZoneRemainingSize(), getInternalFlashRemaningSize());
}

void plat_beep(const uint8_t *seq, unsigned len, int id)
{
    if (len)
        printf("beep %d\n", id);
}
