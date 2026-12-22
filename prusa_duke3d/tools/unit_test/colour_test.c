// PC unit test of the colours' byte order, from PALETTE.DAT to the display. No GRP needed: the
// palette here has 256 different colours in PALETTE.DAT's format (R, G, B, 0-63 each).
//
// They go the game's way, through the unchanged sources: setbrightness() (engine.c),
// VBE_setPalette() (display.c), xb_set_palette(), startDisplayRefresh() and xb_lcd_pixels()
// (port/duke_port.c), the bytes port/xb_main.c sends. Each colour also goes through the display
// driver's own lcd_fill() (platform/xbuddy/lcd.c on fake registers, tools/unit_test/fake_lcd),
// which shows it right on every printer: the bytes must be the same.
//   make unit-test
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board.h" // fake_lcd/
#include "duke_port.h"
#include "lcd.h"

void setbrightness(uint8_t brightness, const uint8_t *pal); // engine.c
void startDisplayRefresh(uint8_t buffer, unsigned int rows); // duke_port.c
void *getDisplayFrameBuffer(int num);

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { if (failures++ < 8) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

// The engine's brightness table (TABLES.DAT): level 0 leaves the colours as they are.
#define ROW(n) n, n + 1, n + 2, n + 3, n + 4, n + 5, n + 6, n + 7
const uint8_t britable[16][64] = {{ROW(0), ROW(8), ROW(16), ROW(24), ROW(32), ROW(40), ROW(48), ROW(56)}};

// What the display driver sent last
fake_spi_t fake_spi6 = { .SR = SPI_SR_TXE };
fake_dma_stream_t fake_dma2_stream5;
fake_rcc_t fake_rcc;
GPIO_TypeDef fake_gpio;
static uint8_t sent[3];
static uint32_t sent_len;
void fake_dma_sent(const uint8_t *data, uint32_t len)
{
    sent_len = len;
    if (len == 3) memcpy(sent, data, 3);
}

// The game's picture as the printer sends it
static uint8_t game[256 * 3];
static int frames;
void xb_frame(const uint8_t *fb, const uint8_t *pal, int rows)
{
    CHECK(rows == 240, "%d rows", rows);
    xb_lcd_pixels(game, fb, pal, 256);
    frames++;
}

int main(void)
{
    static uint8_t dat[256 * 3] = {
        63, 0, 0,   // red: the health digits
        0, 63, 0,   // green
        0, 0, 63,   // blue
        63, 63, 0,  // yellow: the city's windows
        50, 33, 22, // skin
    };
    for (int i = 5; i < 256; i++) {
        dat[3 * i] = (uint8_t)(i & 63);
        dat[3 * i + 1] = (uint8_t)(i * 7 & 63);
        dat[3 * i + 2] = (uint8_t)(63 - i / 4);
    }
    setbrightness(0, dat);
    uint8_t *fb = getDisplayFrameBuffer(0);
    for (int i = 0; i < 256; i++) fb[i] = (uint8_t)i;
    startDisplayRefresh(0, 240);
    CHECK(frames == 1, "%d frames", frames);

    for (int i = 0; i < 256; i++) {
        const uint8_t *c = dat + 3 * i, *g = game + 3 * i;
        lcd_fill(0, 0, 1, 1, (uint32_t)(c[0] << 18 | c[1] << 10 | c[2] << 2)); // 0xRRGGBB
        CHECK(sent_len == 3 && !memcmp(g, sent, 3),
              "colour %d (R %d G %d B %d): the game sends %d %d %d, lcd_fill() %d %d %d", i,
              c[0], c[1], c[2], g[0], g[1], g[2], sent[0], sent[1], sent[2]);
    }
    // ... and that is B, G, R, as Prusa's firmware sends it (MADCTL 0xE0, COLMOD 0x66)
    CHECK(game[0] == 0 && game[1] == 0 && game[2] == 252, "red goes out as %d %d %d, not as B, G, R", game[0], game[1], game[2]);

    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("OK: colours: 256 of PALETTE.DAT's R, G, B reach the display as B, G, R, like lcd_fill()'s\n");
    return 0;
}
