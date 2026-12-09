/*
 prusa_quake: STM32F427 flash registers for flash_cache.c, nothing else calls this.
 Erase/program sequences as RM0090 3.6; option bytes are only read (OPTCR, OPTCR1).
 Built only with the flash cache (CACHE=on, the default); CACHE=off leaves this file out.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "flash_hal.h"
#include "board.h"
#include <string.h>

#define SR_ERRORS (FLASH_SR_WRPERR | FLASH_SR_PGAERR | FLASH_SR_PGPERR | FLASH_SR_PGSERR)

uint32_t hal_flash_size_kb(void)
{
    return *(const volatile uint16_t *) 0x1FFF7A22u;
}

uint32_t hal_optcr(void)
{
    return FLASH->OPTCR;
}

uint32_t hal_optcr1(void)
{
    return FLASH->OPTCR1;
}

static void unlock(void)
{
    if (FLASH->CR & FLASH_CR_LOCK)
    {
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
    FLASH->SR = FLASH_SR_EOP | SR_ERRORS;
}

// In RAM, interrupts off: from STRT to the end nothing is fetched from flash (a bank 1
// erase would stall the CPU, no watchdog kick for up to 2 s); the IWDG is kicked while waiting.
__attribute__((section(".ramfunc"), noinline, long_call)) static void erase_ram(uint32_t cr)
{
    IWDG->KR = 0xAAAA;
    FLASH->CR = cr;
    FLASH->CR = cr | FLASH_CR_STRT;
    while (FLASH->SR & FLASH_SR_BSY)
        IWDG->KR = 0xAAAA;
    FLASH->CR = FLASH_CR_LOCK;
}

static void dcache_reset(void)
{
    FLASH->ACR &= ~FLASH_ACR_DCEN;
    FLASH->ACR |= FLASH_ACR_DCRST;
    FLASH->ACR &= ~FLASH_ACR_DCRST;
    FLASH->ACR |= FLASH_ACR_DCEN;
}

int hal_erase_sector(uint8_t snb, uint32_t base, uint32_t size)
{
    (void) base, (void) size;
    unlock();
    __disable_irq();
    erase_ram(FLASH_CR_PSIZE_1 | FLASH_CR_SER | ((uint32_t) snb << FLASH_CR_SNB_Pos));
    __enable_irq();
    dcache_reset();
    return (FLASH->SR & SR_ERRORS) ? -1 : 0;
}

int hal_program(uint32_t dst, const uint8_t *src, uint32_t len)
{
    unlock();
    FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_PG;
    for (uint32_t i = 0; i < len; i += 4)
    {
        uint32_t w;
        memcpy(&w, src + i, 4);
        *(volatile uint32_t *) (dst + i) = w;
        __DSB();
        while (FLASH->SR & FLASH_SR_BSY)
            ;
        if (!(i & 1023))
            IWDG->KR = 0xAAAA;
        if (FLASH->SR & SR_ERRORS)
            break;
    }
    FLASH->CR = FLASH_CR_LOCK;
    dcache_reset();   // reads of the words just written must not come from the data cache
    return (FLASH->SR & SR_ERRORS) ? -1 : 0;
}
