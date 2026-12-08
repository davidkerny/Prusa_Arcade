/*
 prusa_quake: "external memory" for the engine.

 MG24Quake reads its PAK from SPI flash through these calls. Here every game file is in
 readable memory (the PC test: RAM; the printer: the per-level cache in internal flash),
 so a read is a memcpy. The one exception is the NVM window (settings and savegames),
 a virtual address range the engine computes offsets in; it goes to port_nvm_read/write.

 Copyright (C) 2023-2024 Nicola Wrachien (next-hack), 2026 prusa_quake. GPL v2 or later.
 */
#ifndef EXTMEMORYWIN32_H
#define EXTMEMORYWIN32_H
#include <string.h>
#include <stdint.h>
#define USE_EXT_MEMORY 1
// NVM window: [NVM_BASE, NVM_BASE + NVM_SIZE); extMemGetSize() is its end, the engine puts
// nvmData_t at extMemGetSize() - sizeof(nvmData_t).
#define NVM_BASE              0xC0000000u
#define NVM_SIZE              (65536 * 13)       // >= sizeof(nvmData_t), checked in port/sys_port.c
#define EXT_MEMORY_SIZE       (NVM_BASE + NVM_SIZE)
#define extMemGetSize()       EXT_MEMORY_SIZE
#define EXT_MEMORY_PAGE_SIZE  4096
#define EXT_MEM_BYTE_TIME     1
#define EXT_MEM_ACCESS_TIME   65
#define isNvm(a)              ((uint32_t) (uintptr_t) (a) - NVM_BASE < NVM_SIZE)   // the PC test reserves this range
void port_nvm_read(uint32_t offset, void *dest, unsigned length);
void port_nvm_write(uint32_t offset, const void *src, unsigned length);
void port_nvm_erase(uint32_t offset, unsigned length);

void *extMemGetDataFromCurrentAddress(void *dest, unsigned int length);
void extMemProgram(uint32_t address, uint8_t *buffer, uint32_t size);
void *extMemGetDataFromAddress(void *dest, void *source, unsigned int length);
uint8_t extMemGetByteFromAddress(void *address);
uint8_t extMemGetByteFromCurrentAddress(void);
void extMemSetCurrentAddress(void *address);
void *extMemStartAsynchDataRead(void *address, void *dest, uint32_t cnt);
void extMemWaitAsynchDataRead(void);
int extMemHasAsynchDataReadFinished(void);
void extMemAsynchReadByteFromAddress(void *address);
uint8_t extMemGetDMAByte(void);
// The pak's files ("external flash" for MG24Quake) are in [ext_lo, ext_hi): the engine copies
// what it needs from there into small RAM buffers through the calls below, as it did from SPI
// flash. Its own internal-flash cache (internalFlash.c) must lie outside this range.
extern uint8_t *ext_lo, *ext_hi;
static inline int isOnExternalFlash(void *address)
{
    return (uintptr_t) address - (uintptr_t) ext_lo < (uintptr_t) (ext_hi - ext_lo);
}
static inline int extMemGetRemainingBytes(void)
{
    return 0;
}
static inline void extMemErase(uint32_t address, uint32_t size)
{
    if (isNvm(address))
        port_nvm_erase(address - NVM_BASE, size);
}
static inline void extMemStopDMA(void)
{
}
#endif
