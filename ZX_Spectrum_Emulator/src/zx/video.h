// Spectrum screen -> 480x320 RGB666 display.
//
// The 256x192 picture is scaled 1.5x to 384x288 and centred; the rest is border, with
// its colour taken per scanline (loading stripes, multicolour borders). The screen is cut
// into 112 horizontal bands; only bands that changed are converted and sent, by DMA, in
// the background while the next frame is emulated.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define VID_W 480
#define VID_H 320
#define VID_PIC_X 48
#define VID_PIC_Y 16

void video_init(void);
void video_frame_end(void);      // after zx_run_frame(): pick up border and flash, start sending
void video_invalidate(void);     // redraw everything (after a menu)
void video_set_smooth(bool on);  // blend the in-between pixels of the 1.5x scaling
bool video_smooth(void);
void video_set_clip(uint16_t y_end); // rows >= y_end are covered by an overlay (VID_H = none)
void video_stop(void);           // wait for the last band, then leave the display alone
bool video_idle(void);
void video_dma_done(void);       // the platform calls this when a band transfer finishes

// RGB666 bytes (B, G, R) of Spectrum colour 0..15 (8..15 = bright).
const uint8_t *video_palette(uint8_t c);

// Implemented by the platform.
void vport_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h); // then pixel data follows
void vport_dma(const uint8_t *data, uint32_t len);                 // async; video_dma_done() after
uint32_t vport_irq_save(void);
void vport_irq_restore(uint32_t state);
