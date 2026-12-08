// prusa_quake: flash register access for flash_cache.c (flash_hal_stm32.c; a mock in the unit test).
#pragma once
#include <stdint.h>

uint32_t hal_flash_size_kb(void);   // 0x1FFF7A22
uint32_t hal_optcr(void);           // FLASH_OPTCR, read only
uint32_t hal_optcr1(void);          // FLASH_OPTCR1, read only
int hal_erase_sector(uint8_t snb, uint32_t base, uint32_t size);   // 0 = ok
int hal_program(uint32_t dst, const uint8_t *src, uint32_t len);   // words; 0 = ok
