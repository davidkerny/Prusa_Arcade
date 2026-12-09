/*
 prusa_quake: the only xFLASH (W25Q64 on SPI5) writer. -xflash builds only.
 Writes and erases only inside the official littlefs region 0x043000-0x7FFFFF (blocks 67+,
 XFLASH.md); 4 KB sector erase (0x20) and page program (0x02) only: no 32/64 KB or chip erase.
 Refuses everything until xf_init() saw the W25Q64 IDs (0x90: EF 16, 0x9F: EF 40 17).
 */
#pragma once
#include <stdint.h>

#define XF_MIN 0x00043000u   // first byte of the official littlefs (block 67)
#define XF_END 0x00800000u   // end of the 8 MB chip

int xf_init(uint8_t id90[2], uint8_t id9f[3]);   // 0: W25Q64 found, writes allowed
int xf_read(uint32_t addr, void *dst, uint32_t len);            // 0 ok, -1 refused
int xf_program(uint32_t addr, const void *src, uint32_t len);   // 0 ok, -1 refused, -2 timeout
int xf_erase4k(uint32_t addr);                                  // 0 ok, -1 refused, -2 timeout
