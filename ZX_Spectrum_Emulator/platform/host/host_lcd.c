// PC build: lcd_fill / lcd_text straight into the framebuffer, same results as the printer's
// lcd.c (6-bit colour, the same font and line wrapping).
#include "lcd.h"

#include <stdbool.h>

#include "../xbuddy/font5x7.h"

extern uint8_t host_fb[LCD_H][LCD_W][3];

static void px(int x, int y, uint32_t rgb) {
    if (x < 0 || y < 0 || x >= LCD_W || y >= LCD_H)
        return;
    host_fb[y][x][0] = (rgb >> 16) & 0xFC;
    host_fb[y][x][1] = (rgb >> 8) & 0xFC;
    host_fb[y][x][2] = rgb & 0xFC;
}

void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb) {
    for (unsigned r = 0; r < h; r++)
        for (unsigned c = 0; c < w; c++)
            px(x + c, y + r, rgb);
}

void lcd_text(uint16_t x, uint16_t y, const char *s, uint32_t fg, uint32_t bg, unsigned scale) {
    if (scale < 1) scale = 1;
    const unsigned cw = 6 * scale, ch = 8 * scale;
    for (; *s; s++, x += cw) {
        if (*s == '\n') { y += ch; x = (uint16_t)(0 - cw + 8); continue; }
        if (x + cw > LCD_W) { x = 8; y += ch; }
        if (y + ch > LCD_H) return;
        const unsigned c = (*s < 0x20 || *s > 0x7E) ? '?' - 0x20 : *s - 0x20;
        for (unsigned row = 0; row < ch; row++)
            for (unsigned col = 0; col < cw; col++) {
                const unsigned fc = col / scale, fr = row / scale;
                const bool on = fc < 5 && fr < 7 && (font5x7[c][fc] >> fr) & 1;
                px(x + col, y + row, on ? fg : bg);
            }
    }
}

// raw window writes (unused by the app, kept for API parity)
void vport_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) { vport_window(x, y, w, h); }
void lcd_wait_dma(void) {}
void lcd_end_write(void) {}
