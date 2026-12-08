// prusa_duke3d: next-hack caches tables and level data into the MCU's internal flash at run time.
// Here that "flash" is a prebuilt image (tools: cachegen) and the engine's stores only check
// that they match it: nothing is ever written to flash (SAFETY.md claim 3).
#ifndef INTERNAL_FLASH_H
#define INTERNAL_FLASH_H
#include <stdint.h>
void *storeToInternalFlash(const void *buffer, int size);
void storeToInternalFlashAndFree(void **buffer, int size);
void *getCurrentInternalFlashPtr(void);
void *storeToInternalFlashAlign(const void *buffer, int size);
void *reserveInternalFlashSize(uint32_t size);
void *storeToInternalFlashAtPointer(const void *buffer, const void *flashPos, int size);
void internalFlashResetToCommonZoneEnd(void);
void internalFlashSetCommonZone(void);
void internalFlashInit(void);
int internalFlashSpaceLeft(void);
// Stores whose content may differ from the recorded one (the skill decides which sprites
// spawn): they return the recorded copy and leave the differences to the caller.
const void *xb_store_base(const void *buffer, int size);
const void *xb_store_base_at(const void *buffer, const void *flashPos, int size);
static inline void flashErasePage(uint32_t *pageAddress) { (void)pageAddress; }
#endif
