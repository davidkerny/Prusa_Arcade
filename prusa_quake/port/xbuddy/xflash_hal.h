/*
 prusa_quake: SPI5 bus to the xBuddy's W25Q64 (xFLASH), the hardware half of xflash.c.
 Only xflash.c calls these (SAFETY.md). -xflash builds only.
 */
#pragma once
#include <stdint.h>

void xfh_init(void);             // SPI5 + PF2/7/8/9, mode 0, CS high
void xfh_cs(int low);            // 1: select the chip
uint8_t xfh_xfer(uint8_t out);   // one byte out, one in
void xfh_kick(void);             // watchdog while the chip is busy
uint32_t xfh_ms(void);
