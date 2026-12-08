/*
 Quake port to Silicon Labs EFR32MG24 and MGM240x by Nicola Wrachien (next-hack), GPL v2+.
 prusa_quake: the engine's internal-flash store on top of port/pcache.c (the cache region of
 the printer's flash, or its emulation in the PC test). Same calls as MG24Quake's version;
 writes only go to erased or equal words (pcache_engine_write checks).
 */
#include "quakedef.h"
#include "internalFlash.h"
#include "pcache.h"

#define CHECK_ALIGN(size)     if ((uint32_t)size & 3)  Sys_Error("Error, storing non word-aligned object (%d) at line %d", size, __LINE__);

void internalFlashInit(void)
{
}

void internalFlashSetCommonZone(void)
{
    pcache_set_common();
}

void internalFlashResetToCommonZoneEnd(void)
{
    // the level part was erased by port_level_reset() (pcache_level_reset)
}

int getInternalFlashRemaningSize(void)
{
    return pcache_engine_free();
}

int internalFlashUsed(void)
{
    return pcache_engine_used();
}

int internalFlashCommonSize(void)
{
    return 0;
}

void eraseInternalFlash(int sections)
{
    (void) sections;
}

void *getCurrentInternalFlashPtr(void)
{
    return pcache_engine_ptr();
}

void *reserveInternalFlashSize(int size)
{
    CHECK_ALIGN(size);
    void *p = pcache_engine_alloc(size);
    if (!p)
        Sys_Error("Level data does not fit in flash (reserve %d)", size);
    return p;
}

static void store(void *dst, const void *buffer, int size)
{
    uint32_t chunk[64];
    for (int done = 0; done < size; done += sizeof chunk)
    {
        int n = size - done < (int) sizeof chunk ? size - done : (int) sizeof chunk;
        const void *src = (const byte *) buffer + done;
        if (isOnExternalFlash((void *) src))
            src = extMemGetDataFromAddress(chunk, (void *) src, n);
        pcache_engine_write((uint8_t *) dst + done, src, n);
    }
}

#undef storeToInternalFlash
void *storeToInternalFlash(const void *buffer, int size)
{
    CHECK_ALIGN(size);
    void *p = pcache_engine_alloc(size);
    if (!p)
        Sys_Error("Level data does not fit in flash (%d more bytes)", size);
    store(p, buffer, size);
    return p;
}

void *storeToInternalFlashAtPointer(void *buffer, void *flashPos, int size)
{
    CHECK_ALIGN(flashPos);
    CHECK_ALIGN(size);
    store(flashPos, buffer, size);
    return flashPos;
}

#ifdef XB_HOST
void *storeToInternalFlashLog(const void *buffer, int size, const char *function)
{
    printf("Caching to flash. requested %d function %s\n", size, function);
    return storeToInternalFlash(buffer, size);
}
#endif
