// prusa_duke3d: next-hack's external SPI flash API, served from the data pack in internal flash
// (port/duke_port.c). Addresses are virtual: 0x40000000 + offset in the converted GRP image.
#ifndef EXT_MEMORY_H
#define EXT_MEMORY_H
#include <stdint.h>
#include <string.h>
#include "i_memory.h"
#define SPI_ADDRESS_MASK      0x3FFFFFFF
#define EXT_MEM_BYTE_TIME     1
#define EXT_MEM_ACCESS_TIME   65
#define EXT_MEMORY_SIZE       (32 * 1024 * 1024)   // virtual; the settings/savegame area at its end is RAM only
extern uint32_t xb_ext_pos;   // current read address (offset)
void xb_ext_read(void *dest, uint32_t offset, uint32_t length);
static inline uintptr_t xb_ext_ofs(uintptr_t a) { return a & SPI_ADDRESS_MASK; }
#define isOnExternalFlash(a) (((uintptr_t)(a)) >> 30 == 1) // 0x40000000-0x7FFFFFFF
static inline int extMemGetSize(void) { return EXT_MEMORY_SIZE; }
static inline void extMemSetCurrentAddress(uintptr_t address) { xb_ext_pos = xb_ext_ofs(address); }
static inline void *extMemGetDataFromCurrentAddress(void *dest, unsigned int length)
{
    xb_ext_read(dest, xb_ext_pos, length);
    xb_ext_pos += length;
    return dest;
}
static inline void *extMemGetDataAligned(void *dest, unsigned int length) { return extMemGetDataFromCurrentAddress(dest, length); }
static inline void *extMemGetDataFromAddress(void *dest, const void *src, unsigned int length)
{
    extMemSetCurrentAddress((uintptr_t)src);
    return extMemGetDataFromCurrentAddress(dest, length);
}
static inline uint8_t extMemGetByteFromAddress(const void *addr) { uint8_t b; extMemGetDataFromAddress(&b, addr, 1); return b; }
static inline void *extMemStartAsynchDataRead(uintptr_t address, void *dest, uint32_t cnt)
{
    xb_ext_read(dest, xb_ext_ofs(address), cnt);
    return (uint8_t *)dest + (address & 3);
}
static inline void extMemWaitAsynchDataRead(void) {}
static inline int extMemHasAsynchDataReadFinished(void) { return 1; }
static inline void extMemSetMemBusyBackgroundTask(void *task) { (void)task; }
// Writes (settings, savegames, the tile pointer backup) go nowhere: no flash is ever written.
static inline void extMemProgram(uintptr_t address, uint8_t *buffer, uint32_t size) { (void)address; (void)buffer; (void)size; }
static inline void extMemErase(uintptr_t address, uint32_t size) { (void)address; (void)size; }
#endif
