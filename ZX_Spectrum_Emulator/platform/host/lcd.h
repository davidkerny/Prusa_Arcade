// PC build: the display API of platform/xbuddy/lcd.h, drawing into host_fb.
#pragma once

#include <stdint.h>

#define LCD_W 480
#define LCD_H 320

void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb);
void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
void lcd_write_bytes_dma(const uint8_t *data, uint32_t len);
void lcd_wait_dma(void);
void lcd_end_write(void);
void lcd_text(uint16_t x, uint16_t y, const char *s, uint32_t fg, uint32_t bg, unsigned scale);
