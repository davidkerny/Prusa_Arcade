/*
 prusa_quake: "external memory" reads, see extMemoryWin32.h.
 Copyright (C) 2023-2024 Nicola Wrachien (next-hack), 2026 prusa_quake. GPL v2 or later.
 */
#include "extMemoryWin32.h"
#include "pcache.h"

uint8_t *ext_lo, *ext_hi;   // EXT_BASE .. + pak size (port/data_port.c)
static uint8_t *currentAddress;
static uint8_t dmaByte;

void extMemSetCurrentAddress(void *address)
{
    currentAddress = address;
}

void *extMemGetDataFromAddress(void *dest, void *source, unsigned int length)
{
    if (isOnExternalFlash(source))
        pcache_read((uint32_t) (uintptr_t) source - EXT_BASE, dest, length);
    else if (isNvm(source))
        port_nvm_read((uint32_t) (uintptr_t) source - NVM_BASE, dest, length);
    else
        memcpy(dest, source, length);
    currentAddress = (uint8_t *) source + length;
    return dest;
}

void *extMemGetDataFromCurrentAddress(void *dest, unsigned int length)
{
    return extMemGetDataFromAddress(dest, currentAddress, length);
}

uint8_t extMemGetByteFromAddress(void *address)
{
    uint8_t b;
    extMemGetDataFromAddress(&b, address, 1);
    return b;
}

uint8_t extMemGetByteFromCurrentAddress(void)
{
    return extMemGetByteFromAddress(currentAddress);
}

// "asynchronous" reads complete at once
void *extMemStartAsynchDataRead(void *address, void *dest, uint32_t cnt)
{
    return extMemGetDataFromAddress(dest, address, cnt);
}

void extMemWaitAsynchDataRead(void)
{
}

int extMemHasAsynchDataReadFinished(void)
{
    return 1;
}

void extMemAsynchReadByteFromAddress(void *address)
{
    dmaByte = extMemGetByteFromAddress(address);
}

uint8_t extMemGetDMAByte(void)
{
    return dmaByte;
}

void extMemProgram(uint32_t address, uint8_t *buffer, uint32_t size)
{
    if (isNvm(address))
        port_nvm_write(address - NVM_BASE, buffer, size);
}
