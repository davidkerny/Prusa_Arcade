// prusa_duke3d: next-hack's graphics.h (frame buffer), without the MGM240 display DMA.
#ifndef SRC_GRAPHICS_H_
#define SRC_GRAPHICS_H_
#include "main.h"
#include <stdbool.h>
#include <stdint.h>
#include "port/display.h"
#define NUM_VIDEO_BUFFERS 1
typedef struct
{
    union
    {
        struct
        {
            uint8_t displayFrameBuffer[NUM_VIDEO_BUFFERS][SCREEN_WIDTH * DRAW_BUFFER_HEIGHT];
            uint16_t displayDmaLineBuffer[2][256];  // unused, kept: the engine sizes temp data on it
        };
        uint8_t tempData[SCREEN_WIDTH * DRAW_BUFFER_HEIGHT + 2 * 2 * 256];
    };
#ifdef XB_HOST
    uint8_t hostPad[32768]; // tiles.c keeps MAXTILES pointers here: 8 bytes each on a 64-bit PC
#endif
    uint8_t workingBuffer;
    volatile uint16_t *pPalette;      // RGB565 big-endian, set by display.c
} displayData_t;
extern displayData_t displayData;
static inline int getFrameBufferSize(void) { return SCREEN_WIDTH * DRAW_BUFFER_HEIGHT; }
void startDisplayRefresh(uint8_t bufferNumber, unsigned int rowsToUpdate);
void displayPrintln(bool update, const char *format, ...);
void *getDisplayFrameBuffer(int num);
static inline void waitForDisplayDMA(unsigned int y) { (void)y; }
static inline void waitRenderLine(int y) { (void)y; }
#endif
