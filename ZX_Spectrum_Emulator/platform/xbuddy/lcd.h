// ILI9488 480x320 display on SPI6 (xBuddy), RGB666, 3 bytes per pixel.
#pragma once

#include <stdint.h>

#define LCD_W 480
#define LCD_H 320

void lcd_init(void);
void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb);
void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h); // then lcd_write_pixels
void lcd_write_bytes_dma(const uint8_t *data, uint32_t len);         // async; returns at once
// The same, then done() runs from the DMA interrupt when the transfer is over (once).
void lcd_write_bytes_dma_cb(const uint8_t *data, uint32_t len, void (*done)(void));
void lcd_wait_dma(void);
void lcd_end_write(void);
// Bytes for the status LED chain (leds.c), sent between frames with the display deselected.
void lcd_write_leds(const uint8_t *data, unsigned len);
// The display on the SPI again, at full speed. The error screen starts with it: a crash
// during lcd_write_leds would otherwise leave the display deselected.
void lcd_select(void);

// Tiny 5x7 text for status and error screens (scale 1..4).
void lcd_text(uint16_t x, uint16_t y, const char *s, uint32_t fg, uint32_t bg, unsigned scale);
