// ILI9488 480x320 display on SPI6 (xBuddy), RGB666, 3 bytes per pixel.
#pragma once

#include <stdint.h>

#define LCD_W 480
#define LCD_H 320

void lcd_init(void);
void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb);
void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h); // then lcd_write_pixels
void lcd_write_bytes_dma(const uint8_t *data, uint32_t len);         // async; returns at once
void lcd_wait_dma(void);
void lcd_end_write(void);

// Tiny 5x7 text for status and error screens (scale 1..4).
void lcd_text(uint16_t x, uint16_t y, const char *s, uint32_t fg, uint32_t bg, unsigned scale);
