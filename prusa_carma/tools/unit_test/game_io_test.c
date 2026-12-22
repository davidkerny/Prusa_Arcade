// PC unit test of port/xb_game_io.c (the printer's picture, HUD, menu box and controls) against
// stand-ins for the board calls it makes:
//   display: lcd.h's calls draw on a 480x320 array the way platform/xbuddy/lcd.c does. The bytes of
//            a DMA transfer are taken only when the code next waits for the display, so a buffer
//            written too early is seen; a window outside the display fails; pixels are counted;
//   touch:   two fingers, reported at every poll while down, "lifted" once; reports can get lost;
//   knob:    the button's pin (fake/board.h) and detents.
// Checked: every display pixel of the scaled picture after one push and after two (interlaced),
// buffers, clipping; the HUD's texts read back from the display's pixels, and that only changed
// characters are drawn; the menu box; the controls along scripted timelines.
//   make unit-test   (built for every XGIO_SCALE with XGIO_INTERLACE 0 and 1, ASan and UBSan)
//   game_io_test SHOT.ppm   also saves the display with a picture, the HUD and the menu
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h" // fake/
#include "../../platform/xbuddy/font5x7.h"
#include "../../platform/xbuddy/input.h"
#include "../../platform/xbuddy/lcd.h"
#include "../../platform/xbuddy/touch.h"
#include "xb_game_io.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { if (failures++ < 40) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)
// The HUD, the box and the controls are the same in every build: the default one tells about them, once
static bool told;
#define TELL(...) do { if (XGIO_SCALE == 2 && XGIO_INTERLACE && !told) printf(__VA_ARGS__); } while (0)

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------

#define UNTOUCHED 0x12345678u // no colour: bits above 0xFFFFFF

static uint32_t screen[LCD_H][LCD_W]; // 0x00RRGGBB, 6 bits a channel as the display keeps
static long pushed;                   // pixels sent
static long blood; // ... of them blood on the frame
static int windows, transfers;
static struct { int x0, y0, x1, y1, x, y, bytes; uint8_t rgb[3]; } win;
static const uint8_t *dma_data;
static uint32_t dma_len;
static uint8_t dma_first[LCD_W * 3]; // the transfer's bytes when it was started

static void put(uint32_t rgb) {
    CHECK(win.y <= win.y1, "more pixels than the window %d,%d-%d,%d holds", win.x0, win.y0, win.x1, win.y1);
    if (win.y > win.y1) return;
    screen[win.y][win.x] = rgb & 0xFCFCFC;
    pushed++;
    if (++win.x > win.x1) { win.x = win.x0; win.y++; }
}

static void dma_end(void) {
    const uint8_t *d = dma_data;
    if (!d) return;
    dma_data = NULL;
    CHECK(!memcmp(d, dma_first, dma_len), "a buffer was written while the DMA sent it");
    for (uint32_t i = 0; i < dma_len; i++) {
        win.rgb[win.bytes++] = d[i]; // B, G, R
        if (win.bytes == 3) { win.bytes = 0; put(win.rgb[0] | win.rgb[1] << 8 | (uint32_t)win.rgb[2] << 16); }
    }
}

void lcd_wait_dma(void) { dma_end(); }
void lcd_end_write(void) { dma_end(); }

void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    dma_end();
    CHECK(w && h && x + w <= LCD_W && y + h <= LCD_H, "window %u,%u %ux%u is not on the display", x, y, w, h);
    win.x0 = win.x = x; win.y0 = win.y = y;
    win.x1 = x + w - 1; win.y1 = y + h - 1;
    win.bytes = 0;
    windows++;
}

void lcd_write_bytes_dma(const uint8_t *data, uint32_t len) {
    dma_end();
    CHECK(len && len <= sizeof dma_first, "a transfer of %u bytes", (unsigned)len);
    if (len > sizeof dma_first) len = sizeof dma_first;
    dma_data = data;
    dma_len = len;
    memcpy(dma_first, data, len);
    transfers++;
}

void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb) {
    lcd_set_window(x, y, w, h);
    for (long i = 0; i < (long)w * h; i++) put(rgb);
    if (rgb == 0x5D0303 || rgb == 0x930202 || rgb == 0xC90101) { // blood on the frame: counted apart
        blood += (long)w * h;
        pushed -= (long)w * h;
    }
}

void lcd_text(uint16_t x, uint16_t y, const char *s, uint32_t fg, uint32_t bg, unsigned scale) {
    const unsigned cw = 6 * scale, ch = 8 * scale;
    for (; *s; s++, x += cw) {
        CHECK(x + cw <= LCD_W && y + ch <= LCD_H, "text at %u,%u is not on the display", x, y);
        const unsigned c = (*s < 0x20 || *s > 0x7E) ? '?' - 0x20 : *s - 0x20;
        lcd_set_window(x, y, cw, ch);
        for (unsigned r = 0; r < ch; r++)
            for (unsigned k = 0; k < cw; k++) {
                const unsigned fc = k / scale, fr = r / scale;
                put(fc < 5 && fr < 7 && (font5x7[c][fc] >> fr & 1) ? fg : bg);
            }
    }
}

static void screen_fill(uint32_t v) {
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++) screen[y][x] = v;
}

// The characters at x, y read back from the pixels: '~' = none of the font's (or drawn over)
static const char *text_at(int x, int y, int n, int scale) {
    static char s[2][64];
    static int turn;
    char *t = s[turn ^= 1];
    for (int i = 0; i < n; i++, x += 6 * scale) {
        t[i] = '~';
        for (int c = 0; c < 95; c++) {
            bool same = true;
            uint32_t ink = 0;
            for (int r = 0; same && r < 8 * scale; r++)
                for (int k = 0; same && k < 6 * scale; k++) {
                    const uint32_t v = screen[y + r][x + k];
                    const bool on = k / scale < 5 && r / scale < 7 && (font5x7[c][k / scale] >> (r / scale) & 1);
                    if (on && !ink) ink = v;
                    same = on ? v && v == ink : v == 0;
                }
            if (same) { t[i] = (char)(' ' + c); break; }
        }
    }
    t[n] = 0;
    return t;
}

static void save_ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", LCD_W, LCD_H);
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++) {
            const uint32_t v = screen[y][x];
            fputc(v >> 16 & 255, f); fputc(v >> 8 & 255, f); fputc(v & 255, f);
        }
    fclose(f);
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------

static const char *const scale_name[] = { "", "1:1", "2x", "1.5x" };
static uint32_t rgb[256];

static int zoomed(int n) { return XGIO_SCALE == 3 ? n / 2 * 3 : n * XGIO_SCALE; }

static void set_palette(int seed) {
    for (int i = 0; i < 256; i++) // channels that differ from each other and from entry to entry
        rgb[i] = (uint32_t)i << 16 | (uint32_t)(255 - i) << 8 | (uint32_t)((i * 37 + seed) & 255);
    xgio_set_palette(rgb);
}

// What display pixel x, y of the scaled w x h picture has to be, channel by channel
static uint32_t want_pixel(const uint8_t *p, int pitch, int x, int y) {
    uint32_t v = 0;
    for (int shift = 0; shift < 24; shift += 8) {
#define AT(sx, sy) ((rgb[p[(sy) * pitch + (sx)]] >> shift & 0xFC))
        uint32_t c;
        if (XGIO_SCALE != 3) {
            c = AT(x / XGIO_SCALE, y / XGIO_SCALE);
        } else {
            // of three the first is the first of the two, the last the second, the middle the mean
            const int x0 = x / 3 * 2 + (x % 3 == 2), x1 = x / 3 * 2 + (x % 3 != 0);
            const int y0 = y / 3 * 2 + (y % 3 == 2), y1 = y / 3 * 2 + (y % 3 != 0);
            c = ((AT(x0, y0) + AT(x0, y1)) / 2 + (AT(x1, y0) + AT(x1, y1)) / 2) / 2;
        }
#undef AT
        v |= (c & 0xFC) << shift;
    }
    return v;
}

// A picture in a block of exactly its size (ASan sees a read outside), rows further apart than wide
static uint8_t *gradient(int w, int h, int pitch, int seed) {
    uint8_t *p = malloc((size_t)(pitch * (h - 1) + w));
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) p[y * pitch + x] = (uint8_t)(x + 71 * y + seed);
    return p;
}

enum { EVEN = 1, ODD = 2 };

// whole pushes that send only what changed
#define CHANGES (XGIO_SCALE == 2 && !XGIO_INTERLACE)

// The display rows `rows` of the picture's place show p, the others `other`
static void check_picture(const char *what, const uint8_t *p, int w, int h, int pitch, int rows, const uint8_t *other) {
    const int zw = zoomed(w), zh = zoomed(h), x0 = (LCD_W - zw) / 2, y0 = (LCD_H - zh) / 2;
    int bad = 0, bx = 0, by = 0;
    for (int y = 0; y < zh; y++)
        for (int x = 0; x < zw; x++) {
            const uint8_t *from = rows & (y & 1 ? ODD : EVEN) ? p : other;
            const uint32_t want = from ? want_pixel(from, pitch, x, y) : UNTOUCHED;
            if (screen[y0 + y][x0 + x] != want && !bad++) { bx = x; by = y; }
        }
    CHECK(!bad, "%s: %d of %d pixels wrong, the first at %d,%d: %06X", what, bad, zw * zh, bx, by,
          (unsigned)screen[y0 + by][x0 + bx]);
    bad = 0;
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++)
            if ((x < x0 || x >= x0 + zw || y < y0 || y >= y0 + zh) && screen[y][x] != UNTOUCHED) bad++;
    CHECK(!bad, "%s: %d pixels around the picture touched", what, bad);
}

static unsigned rnd(unsigned n) {
    static unsigned r = 4711;
    r = r * 1103515245u + 12345u;
    return (r >> 8) % n;
}

// Pictures that change here and there, in any order with palettes, boxes and interlaced pushes: after a
// whole push the display is always right, and it was not sent more than the changed pieces' rows
static void test_changes(void) {
    enum { W = 192, H = 120 };
    static uint8_t p[W * H];
    const bool was = xgio_interlaced();
    long sent = 0, all = 0;
    for (int i = 0; i < W * H; i++) p[i] = (uint8_t)(i * 7);
    screen_fill(UNTOUCHED);
    xgio_init();
    screen_fill(UNTOUCHED);
    xgio_interlace(false);
    for (int turn = 0; turn < 600; turn++) {
        char what[32];
        for (int n = rnd(4); n > 0; n--) { // a block of new pixels, down to one pixel
            const int x = rnd(W), y = rnd(H), w = 1 + rnd(rnd(2) ? 4 : W), h = 1 + rnd(rnd(2) ? 2 : 60), v = rnd(256);
            for (int yy = y; yy < y + h && yy < H; yy++)
                for (int xx = x; xx < x + w && xx < W; xx++) p[yy * W + xx] = (uint8_t)(v + xx * (v & 1));
        }
        switch (rnd(40)) {
        case 0: set_palette((int)rnd(256)); break;
        case 1: {
            const char *const line[] = { "a box" };
            xgio_message_box("BOX", line, 1, 0);
            break;
        }
        case 2:
            xgio_interlace(true);
            p[rnd(W * H)] ^= 1;
            xgio_present(p, W, H, W);
            p[rnd(W * H)] ^= 1;
            xgio_interlace(false);
            break;
        }
        pushed = 0;
        xgio_present(p, W, H, W);
        sent += pushed;
        all += zoomed(W) * zoomed(H);
        snprintf(what, sizeof what, "changes, picture %d", turn);
        check_picture(what, p, W, H, W, EVEN | ODD, NULL);
        if (failures > 5) break;
    }
    CHECK(!CHANGES || sent < all / 2, "%ld of %ld pixels sent", sent, all);
    if (CHANGES) printf("game_io changes: %ld %% of the pixels sent\n", sent * 100 / all);
    xgio_interlace(was);
    xgio_init();
    screen_fill(UNTOUCHED);
}

static void test_picture(void) {
    const int w = 192, h = 120, pitch = 192 + 13, area = zoomed(w) * zoomed(h);
    uint8_t *a = gradient(w, h, pitch, 0), *b = gradient(w, h, pitch, 100);
    set_palette(0);
    screen_fill(UNTOUCHED);

    pushed = windows = transfers = 0;
    xgio_present(a, w, h, pitch);
    const long px1 = pushed;
    const int win1 = windows, dma1 = transfers;
    check_picture("push 1", a, w, h, pitch, XGIO_INTERLACE ? EVEN : EVEN | ODD, NULL);
    CHECK(px1 == (XGIO_INTERLACE ? area / 2 : area), "a push is %ld pixels of %d", px1, area);
    CHECK(!dma_data, "the last transfer is still going when xgio_present() returns");
    xgio_present(a, w, h, pitch);
    if (CHANGES) CHECK(pushed == px1 + zoomed(w) * 2, "the same picture again: %ld pixels", pushed - px1);
    else CHECK(pushed == px1 * 2, "two pushes are %ld pixels", pushed);
    check_picture("push 2", a, w, h, pitch, EVEN | ODD, NULL);
    // the next picture: the rows alternate on
    xgio_present(b, w, h, pitch);
    check_picture("push 3", b, w, h, pitch, XGIO_INTERLACE ? EVEN : EVEN | ODD, a);
    xgio_present(b, w, h, pitch);
    check_picture("push 4", b, w, h, pitch, EVEN | ODD, NULL);
    // new colours come with the next pictures
    set_palette(5);
    xgio_present(b, w, h, pitch);
    xgio_present(b, w, h, pitch);
    check_picture("new palette", b, w, h, pitch, EVEN | ODD, NULL);
    printf("game_io %s%s: %dx%d at %d,%d right in every pixel, %ld pixels a push in %d transfers and %d windows\n",
           scale_name[XGIO_SCALE], XGIO_INTERLACE ? " interlaced" : "", zoomed(w), zoomed(h), (LCD_W - zoomed(w)) / 2,
           (LCD_H - zoomed(h)) / 2, px1, dma1, win1);
    free(a);
    free(b);

    // other sizes: centred, never off the display, nothing read outside the picture
    static const int sizes[][2] = { { 320, 200 }, { 256, 160 }, { 192, 121 }, { 191, 119 }, { 480, 320 },
                                    { 640, 480 }, { 97, 50 }, { 2, 2 }, { 1, 1 }, { 0, 0 } };
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        const int sw = sizes[i][0], sh = sizes[i][1], sp = sw + 3;
        const int most_w = XGIO_SCALE == 2 ? 240 : XGIO_SCALE == 3 ? 320 : 480;
        const int most_h = XGIO_SCALE == 2 ? 160 : XGIO_SCALE == 3 ? 212 : 320;
        const int cw = sw < most_w ? sw : most_w, ch = sh < most_h ? sh : most_h; // the part shown
        uint8_t *p = sw ? gradient(sw, sh, sp, 0) : NULL;
        char what[32];
        snprintf(what, sizeof what, "%dx%d", sw, sh);
        screen_fill(UNTOUCHED);
        xgio_present(p, sw, sh, sp);
        xgio_present(p, sw, sh, sp);
        if (zoomed(cw) && zoomed(ch))
            check_picture(what, p + (sh - ch) / 2 * sp + (sw - cw) / 2, cw, ch, sp, EVEN | ODD, NULL);
        free(p);
    }
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------

static long hud_draw(const xgio_hud_t *h) {
    pushed = 0;
    blood = 0;
    xgio_hud(h);
    return pushed;
}

#define CHARS(n) ((long)(n) * 12 * 16) // pixels of n characters at 2x

static void expect_text(const char *what, int x, int y, int scale, const char *want) {
    const char *is = text_at(x, y, (int)strlen(want), scale);
    CHECK(!strcmp(is, want), "%s shows \"%s\", want \"%s\"", what, is, want);
}

static void test_hud(void) {
    xgio_hud_t h = { .clock_ms = 83456, .credits = 12500, .laps = 1, .laps_total = 4, .peds = 9, .peds_total = 135,
                     .speed = 99, .damage = 7, .rivals = 3 };
    static const char row40[] = "                                        ";
    screen_fill(UNTOUCHED);
    xgio_init();
    int dark = 0;
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++) dark += screen[y][x] == 0;
    CHECK(dark == LCD_W * LCD_H, "xgio_init() left %d pixels", LCD_W * LCD_H - dark);

    const long first = hud_draw(&h);
    expect_text("time", 177, 9, 3, "01:23.4");
    expect_text("laps", 8, 17, 2, "1/4  ");
    expect_text("laps' label", 8, 5, 1, "LAPS");
    expect_text("peds", 84, 17, 2, "9/135  ");
    expect_text("peds' label", 84, 5, 1, "PEDS");
    expect_text("credits", 318, 17, 2, "12500  ");
    expect_text("credits' label", 318, 5, 1, "CREDITS");
    expect_text("rivals", 438, 17, 2, "3 ");
    expect_text("rivals's label", 438, 5, 1, "RIVALS");
    expect_text("speed", 438, 77, 2, " 99");
    expect_text("speed's label", 438, 65, 1, "KM/H");
    expect_text("damage", 438, 181, 2, " 7%");
    expect_text("damage's label", 438, 169, 1, "DAMAGE");

    // the picture's place, at the biggest scale, is not the HUD's
    int in_picture = 0;
    for (int y = 40; y < 280; y++)
        for (int x = 48; x < 432; x++) in_picture += screen[y][x] != 0;
    CHECK(!in_picture, "the HUD drew %d pixels into the picture", in_picture);

    long px = hud_draw(&h);
    CHECK(px == 0, "the same HUD again: %ld pixels", px);

    // one thing changed: only its changed characters are sent
#define STEP(change, want_px, what, x, y, scale, text) do { \
        change; px = hud_draw(&h); \
        CHECK(px == (want_px), #change ": %ld pixels, want %ld", px, (long)(want_px)); \
        expect_text(what, x, y, scale, text); \
        px = hud_draw(&h); CHECK(px == 0, #change ", then the same again: %ld pixels", px); } while (0)
    STEP(h.clock_ms = 83499, 0, "time", 177, 9, 3, "01:23.4"); // the same tenth
    STEP(h.clock_ms = 83500, 18 * 24, "time", 177, 9, 3, "01:23.5");
    STEP(h.clock_ms = 59999, 4 * 18 * 24, "time", 177, 9, 3, "00:59.9");
    STEP(h.clock_ms = 0, 3 * 18 * 24, "time", 177, 9, 3, "00:00.0");
    STEP(h.clock_ms = 5999999, 5 * 18 * 24, "time", 177, 9, 3, "99:59.9");
    STEP(h.clock_ms = 6000000, 7 * 18 * 24, "time", 177, 9, 3, "100:00 "); // no room for the tenths
    STEP(h.clock_ms = 6059999, 2 * 18 * 24, "time", 177, 9, 3, "100:59 ");
    STEP(h.clock_ms = 0xFFFFFFFFu, 7 * 18 * 24, "time", 177, 9, 3, "9999:59");
    STEP(h.laps = 2, CHARS(1), "laps", 8, 17, 2, "2/4  ");
    STEP((h.laps = 10, h.laps_total = 12), CHARS(5), "laps", 8, 17, 2, "10/12");
    STEP(h.peds = 10, CHARS(6), "peds", 84, 17, 2, "10/135 ");
    STEP(h.peds = 11, CHARS(1), "peds", 84, 17, 2, "11/135 ");
    STEP(h.peds = 135, CHARS(6), "peds", 84, 17, 2, "135/135");
    STEP(h.speed = 100, CHARS(3), "speed", 438, 77, 2, "100");
    STEP(h.speed = 101, CHARS(1), "speed", 438, 77, 2, "101");
    STEP(h.speed = 5, CHARS(3), "speed", 438, 77, 2, "  5");
    STEP(h.speed = 60000, CHARS(3), "speed", 438, 77, 2, "999");
    STEP(h.damage = 8, CHARS(1), "damage", 438, 181, 2, " 8%");
    STEP(h.damage = 99, CHARS(2), "damage", 438, 181, 2, "99%");
    STEP(h.damage = 200, 0, "damage", 438, 181, 2, "99%");
    STEP(h.credits = 12600, CHARS(1), "credits", 318, 17, 2, "12600  ");
    STEP(h.credits = -250, CHARS(3), "credits", 318, 17, 2, "-250   ");
    STEP(h.credits = 9999999, CHARS(7), "credits", 318, 17, 2, "9999999");
    // numbers too wide for their field: the most it can show, never the first digits of a bigger one
    STEP(h.credits = 10000000, 0, "credits", 318, 17, 2, "9999999");
    STEP(h.credits = INT32_MIN, CHARS(1), "credits", 318, 17, 2, "-999999");
    STEP((h.peds = 999, h.peds_total = 999), CHARS(6), "peds", 84, 17, 2, "999/999");
    STEP(h.peds_total = 1000, CHARS(4), "peds", 84, 17, 2, "999    ");
    STEP((h.peds = 65535, h.peds_total = 65535), CHARS(5), "peds", 84, 17, 2, "65535  ");
    STEP(h.laps_total = 100, CHARS(3), "laps", 8, 17, 2, "10   ");
    STEP(h.rivals = 1, CHARS(1), "rivals", 438, 17, 2, "1 ");
    STEP(h.rivals = 0, CHARS(1), "rivals", 438, 17, 2, "0 ");

    // blood on the frame: with a kill only, beside the picture and the fields only
    CHECK(blood == 0, "blood without a kill: %ld pixels", blood);
    xgio_init();
    h.peds = 0;
    hud_draw(&h);
    CHECK(blood == 0, "blood before the first kill: %ld pixels", blood);
    for (int i = 1; i <= 2000; i++) {
        h.peds = (uint16_t)i;
        hud_draw(&h);
        CHECK(blood > 0, "kill %d: no blood", i);
        hud_draw(&h);
        CHECK(blood == 0, "kill %d bleeds twice", i);
    }
    in_picture = 0;
    for (int y = 40; y < 280; y++)
        for (int x = 48; x < 432; x++) in_picture += screen[y][x] != 0;
    CHECK(!in_picture, "%d pixels of blood in the picture", in_picture);
    expect_text("laps under 2000 dead", 8, 17, 2, "10   ");
    expect_text("speed under 2000 dead", 438, 77, 2, "999");
    expect_text("speed's label under 2000 dead", 438, 65, 1, "KM/H");
    expect_text("damage under 2000 dead", 438, 181, 2, "99%");
    expect_text("damage's label under 2000 dead", 438, 169, 1, "DAMAGE");

    // the message: centred, for a time or until replaced
    h.now_ms = 1000;
    STEP(h.message = "PED BONUS", CHARS(8), "message", 14 * 12, 283, 2, " PED BONUS "); // the space is one already
    h.now_ms = 1000000;
    STEP(h.message = "LAP BONUS", CHARS(3), "message", 14 * 12, 283, 2, " LAP BONUS "); // 3 letters differ
    STEP(h.message_until = 1002500, 0, "message", 14 * 12, 283, 2, " LAP BONUS ");
    STEP(h.now_ms = 1002499, 0, "message", 14 * 12, 283, 2, " LAP BONUS ");
    STEP(h.now_ms = 1002500, CHARS(8), "message", 0, 283, 2, row40);
    STEP(h.now_ms = 1500000, 0, "message", 0, 283, 2, row40);
    h.now_ms = 0xFFFFFF00u; // across the clock's wrap
    STEP(h.message_until = 100, CHARS(8), "message", 14 * 12, 283, 2, " LAP BONUS ");
    STEP(h.now_ms = 99, 0, "message", 14 * 12, 283, 2, " LAP BONUS ");
    STEP(h.now_ms = 100, CHARS(8), "message", 0, 283, 2, row40);
    h.message_until = 0;
    STEP(h.message = NULL, 0, "message", 0, 283, 2, row40);

    // the longest, 64 characters, in two rows: broken at the last space that leaves 40 at most
    h.message = "RECOVERY COSTS 500 CREDITS, AND THE CROWD IS NOT IMPRESSED AT ALL";
    CHECK(strlen(h.message) == 65, "test text of %zu characters", strlen(h.message));
    hud_draw(&h);
    expect_text("long message, row 1", 0, 283, 2, "  RECOVERY COSTS 500 CREDITS, AND THE   ");
    expect_text("long message, row 2", 0, 301, 2, "      CROWD IS NOT IMPRESSED AT AL      "); // the 65th is cut
    h.message = "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZ"; // nowhere to break
    hud_draw(&h);
    expect_text("unbroken message, row 1", 0, 283, 2, "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMN");
    expect_text("unbroken message, row 2", 0, 301, 2, "              OPQRSTUVWXYZ              ");
    h.message = "0123456789012345678901234567890123456789"; // 40: one row
    hud_draw(&h);
    expect_text("40 characters", 0, 283, 2, "0123456789012345678901234567890123456789");
    expect_text("nothing below", 0, 301, 2, row40);
    h.message = "TWO\nROWS\t1"; // control characters are spaces, as nothing else may move the text
    hud_draw(&h);
    expect_text("control characters", 15 * 12, 283, 2, "TWO ROWS 1");
    h.message = "";
    hud_draw(&h);
    expect_text("no message", 0, 283, 2, row40);

    // pictures leave the HUD alone; after xgio_init() all of it is drawn again
    uint8_t *p = gradient(192, 120, 192, 0);
    xgio_present(p, 192, 120, 192);
    xgio_present(p, 192, 120, 192);
    expect_text("speed after a picture", 438, 77, 2, "999");
    expect_text("time after a picture", 177, 9, 3, "9999:59");
    free(p);
    xgio_init();
    CHECK(hud_draw(&h) == first, "after xgio_init() not all of the HUD is drawn again");
    TELL("game_io hud: %ld pixels the first time, 0 with nothing changed, %d a character\n", first, (int)CHARS(1));
#undef STEP
}

// ---------------------------------------------------------------------------
// Menu box
// ---------------------------------------------------------------------------

static const char *const pause_lines[] = { "Continue", "Restart", "Quit" };

static void box_extent(int *x0, int *y0, int *x1, int *y1) {
    *x0 = LCD_W; *y0 = LCD_H; *x1 = *y1 = -1;
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++)
            if (screen[y][x] != UNTOUCHED) {
                if (x < *x0) *x0 = x;
                if (x > *x1) *x1 = x;
                if (y < *y0) *y0 = y;
                if (y > *y1) *y1 = y;
            }
}

static void test_box(void) {
    int x0, y0, x1, y1;
    uint8_t *p = gradient(192, 120, 192, 0);
    xgio_init();
    screen_fill(UNTOUCHED);
    pushed = 0;
    xgio_message_box("PAUSE", pause_lines, 3, 0);
    const long all = pushed;
    box_extent(&x0, &y0, &x1, &y1);
    CHECK(x0 + x1 == LCD_W - 1 && y0 + y1 == LCD_H - 1, "the box %d,%d-%d,%d is not centred", x0, y0, x1, y1);
    CHECK(x0 >= 48 && y0 >= 40, "the box %d,%d-%d,%d covers the HUD", x0, y0, x1, y1);

    pushed = 0;
    xgio_message_box("PAUSE", pause_lines, 3, 0);
    CHECK(pushed == 0, "the same box again: %ld pixels", pushed);
    static uint32_t first[LCD_H][LCD_W];
    memcpy(first, screen, sizeof first);
    pushed = 0;
    xgio_message_box("PAUSE", pause_lines, 3, 1);
    CHECK(pushed > 0 && pushed < all * 2 / 3, "another line selected: %ld pixels, the box %ld", pushed, all);
    CHECK(memcmp(first, screen, sizeof first), "the selection does not show");
    int third = 0; // the third line: its rows are the box's last 30
    for (int y = y1 - 29; y <= y1; y++)
        for (int x = 0; x < LCD_W; x++) third += first[y][x] != screen[y][x];
    CHECK(!third, "a line that kept its state changed");
    xgio_message_box("PAUSE", pause_lines, 3, 0);
    CHECK(!memcmp(first, screen, sizeof first), "selected back and forth: the box looks different");

    // the next picture: whole, no trace of the box, no box around a small picture
    pushed = 0;
    set_palette(0);
    xgio_present(p, 192, 120, 192);
    int left = 0;
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++) {
            const int px = x - (LCD_W - zoomed(192)) / 2, py = y - (LCD_H - zoomed(120)) / 2;
            const bool in = px >= 0 && py >= 0 && px < zoomed(192) && py < zoomed(120);
            left += in ? screen[y][x] != want_pixel(p, 192, px, py) : screen[y][x] != UNTOUCHED && screen[y][x] != 0;
        }
    CHECK(!left, "%d pixels of the box left after a picture", left);
    pushed = 0;
    xgio_present(p, 192, 120, 192);
    CHECK(pushed == (CHANGES ? zoomed(192) * 2 : zoomed(192) * zoomed(120) / (XGIO_INTERLACE ? 2 : 1)),
          "the picture after it: %ld pixels", pushed);

    // the biggest: 9 lines, long ones cut, off the HUD; then a small one: nothing left of the big one
    static const char longest[] = "A line that is much too long for this box to hold it";
    const char *const many[] = { longest, "", "3", "4", "5", "6", "7", "8", longest, "10", "11" };
    xgio_init();
    screen_fill(UNTOUCHED);
    xgio_message_box(longest, many, 11, 8);
    box_extent(&x0, &y0, &x1, &y1);
    CHECK(x0 >= 48 && y0 >= 40 && x1 < 432 && y1 < 280, "the biggest box %d,%d-%d,%d covers the HUD", x0, y0, x1, y1);
    xgio_present(p, 192, 120, 192);
    left = 0;
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++) {
            const int px = x - (LCD_W - zoomed(192)) / 2, py = y - (LCD_H - zoomed(120)) / 2;
            if (px < 0 || py < 0 || px >= zoomed(192) || py >= zoomed(120)) left += screen[y][x] != UNTOUCHED && screen[y][x] != 0;
        }
    CHECK(!left, "%d pixels of the biggest box left around the picture", left);
    xgio_init();
    pushed = 0;
    xgio_message_box(longest, many, 11, 8);
    const long big = pushed;
    xgio_init();
    pushed = 0;
    xgio_message_box(longest, many, 11, 8);
    CHECK(pushed == big, "the same box after xgio_init(): %ld pixels, want %ld", pushed, big);
    xgio_message_box("SURE?", pause_lines + 2, 1, -1);
    int bright = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) bright += screen[y][x] != 0;
    const int small = ((5 + 2) * 12 + 2 * 4) * (30 + 1 * 20 + 6 + 2 * 4); // "SURE?" and one line
    CHECK(bright == small, "the small box after it: %d pixels not black, want %d", bright, small);
    xgio_present(p, 192, 120, 192);
    left = 0;
    for (int y = 0; y < LCD_H; y++)
        for (int x = 0; x < LCD_W; x++) {
            const int px = x - (LCD_W - zoomed(192)) / 2, py = y - (LCD_H - zoomed(120)) / 2;
            if (px < 0 || py < 0 || px >= zoomed(192) || py >= zoomed(120)) left += screen[y][x] != UNTOUCHED && screen[y][x] != 0;
        }
    CHECK(!left, "%d pixels of the boxes left around the picture", left);
    free(p);
    TELL("game_io box: %ld pixels, another line selected: two lines only, gone with the next picture\n", all);
}

// ---------------------------------------------------------------------------
// Controls
// ---------------------------------------------------------------------------

GPIO_TypeDef fake_gpiog;
static uint32_t now;
static int turned;
static struct { bool down; uint16_t x, y; uint8_t id; } finger[2];
static bool lifted;     // a "no finger" report is due
static bool touch_mute; // the controller reports nothing (a report lost, a still finger)
static bool touch_dead; // bus errors
static int touch_polls;

int input_take_detents(void) { const int d = turned; turned = 0; return d; }

int touch_poll(touch_point_t *pts, int max_pts) {
    int n = 0;
    touch_polls++;
    if (touch_dead) return -1;
    if (touch_mute) return -2;
    for (int i = 0; i < 2; i++)
        if (finger[i].down && n < max_pts) pts[n++] = (touch_point_t){ finger[i].x, finger[i].y, finger[i].id };
    if (!n && !lifted) return -2;
    lifted = false;
    return n;
}

static void touch(int i, int x, int y) {
    finger[i].down = true;
    finger[i].x = (uint16_t)x;
    finger[i].y = (uint16_t)y;
    finger[i].id = (uint8_t)i;
}
static void lift(int i) { finger[i].down = false; lifted = true; }
static void press(bool down) { fake_gpiog.IDR = down ? 0 : 1u << 3; } // active low

static xgio_input_t in;
static int recovers, menus, clicks, detents;
static uint32_t steered; // ms the last run() reported the steering key down

static void poll(void) {
    memset(&in, 0x55, sizeof in);
    xgio_input(&in, now);
    recovers += in.recover;
    menus += in.menu;
    clicks += in.click;
    detents += in.detents;
}

// The game polls every `every` ms for ms; what is held at the end stays in `in`
static void run(uint32_t ms, uint32_t every) {
    steered = 0;
    for (uint32_t t = 0; t < ms; t += every) {
        now += every;
        poll();
        if (in.steer) steered += every;
    }
}

static void idle(void) { // all let go, events forgotten
    finger[0].down = finger[1].down = touch_mute = touch_dead = false;
    lifted = true;
    press(false);
    turned = 0;
    run(1000, 50);
    CHECK(!in.accelerate && !in.brake && !in.repair && !in.handbrake && !in.steer, "something held at rest");
    recovers = menus = clicks = detents = 0;
}

#define HELD(a, b, r) (in.accelerate == (a) && in.brake == (b) && in.repair == (r))

static void test_touch(void) {
    // the four zones and their corners
    static const struct { int x, y; char zone; } at[] = {
        { 0, 0, 'a' }, { 239, 159, 'a' }, { 120, 80, 'a' }, { 0, 160, 'b' }, { 239, 319, 'b' }, { 120, 240, 'b' },
        { 240, 0, 'o' }, { 479, 159, 'o' }, { 360, 80, 'o' }, { 240, 160, 'r' }, { 479, 319, 'r' }, { 360, 240, 'r' } };
    for (size_t i = 0; i < sizeof at / sizeof at[0]; i++) {
        idle();
        touch(0, at[i].x, at[i].y);
        run(500, 50);
        CHECK(HELD(at[i].zone == 'a', at[i].zone == 'b', at[i].zone == 'r'), "finger at %d,%d: %d %d %d", at[i].x, at[i].y,
              in.accelerate, in.brake, in.repair);
        CHECK(recovers == (at[i].zone == 'o'), "finger held at %d,%d: %d recoveries", at[i].x, at[i].y, recovers);
        lift(0);
        run(50, 50);
        CHECK(HELD(false, false, false), "finger lifted from %d,%d: still held", at[i].x, at[i].y);
    }

    // two fingers: the throttle stays while the other hand taps recovery three times, then repairs
    idle();
    touch(0, 100, 60);
    run(300, 50);
    for (int i = 0; i < 3; i++) {
        touch(1, 400, 60);
        run(150, 50);
        CHECK(HELD(true, false, false), "throttle lost while recovering");
        lift(1);
        run(150, 50);
        CHECK(HELD(true, false, false), "throttle lost after recovering");
    }
    CHECK(recovers == 3, "3 taps: %d recoveries", recovers);
    touch(1, 400, 250);
    run(150, 50);
    CHECK(HELD(true, false, true), "throttle and repair together");
    finger[0].down = false; // the first finger goes, the second (id 1) is now the only one reported
    run(150, 50);
    CHECK(HELD(false, false, true), "repair alone after the throttle's finger went");
    CHECK(recovers == 3, "repair: %d recoveries", recovers - 3);

    // both pedals, as the PC's two arrows
    idle();
    touch(0, 100, 60);
    touch(1, 100, 260);
    run(100, 50);
    CHECK(HELD(true, true, false), "both pedals");

    // the thumb slides from one pedal to the other, and drifts over the middle: still a pedal
    idle();
    touch(0, 100, 80);
    run(100, 50);
    for (int y = 80; y <= 240; y += 40) { touch(0, 100, y); run(50, 50); }
    CHECK(HELD(false, true, false), "slid down: brake");
    for (int y = 240; y >= 80; y -= 40) { touch(0, 100, y); run(50, 50); }
    for (int x = 100; x <= 300; x += 40) { touch(0, x, 80); run(50, 50); }
    CHECK(HELD(true, false, false) && recovers == 0, "drifted over the middle: throttle %d, %d recoveries", in.accelerate, recovers);
    // repair held, the finger drifts up: no recovery, and repair goes on
    idle();
    touch(0, 400, 200);
    run(100, 50);
    for (int y = 200; y >= 100; y -= 20) { touch(0, 400, y); run(50, 50); }
    CHECK(HELD(false, false, true) && recovers == 0, "repair drifted up: repair %d, %d recoveries", in.repair, recovers);
    // lifted from the pedals and down on recovery between two polls (the same id): a new finger
    idle();
    touch(0, 100, 80);
    run(100, 50);
    touch(0, 400, 80);
    run(50, 50);
    CHECK(HELD(false, false, false) && recovers == 1, "a jump to the other side: throttle %d, %d recoveries", in.accelerate, recovers);

    // another finger (another id) near where the first was, between two polls: it gets its own job
    idle();
    touch(0, 400, 200);
    run(100, 50);
    finger[0].down = false;
    touch(1, 400, 120);
    run(50, 50);
    CHECK(HELD(false, false, false) && recovers == 1, "another finger: repair %d, %d recoveries", in.repair, recovers);

    // no news: what is held stays until it is reported lifted, however long; bus errors let it go
    idle();
    touch(0, 100, 80);
    run(100, 50);
    touch_mute = true;
    run(60000, 70);
    CHECK(HELD(true, false, false), "a finger that keeps still lets the throttle go");
    touch_mute = false;
    run(50, 50);
    CHECK(HELD(true, false, false), "the finger is reported again: no throttle");
    {
        uint32_t silent, errors;
        xgio_touch_stats(&silent, &errors);
        CHECK(silent >= 60000 && silent < 60200, "the longest silence: %u ms", (unsigned)silent);
    }
    lift(0);
    run(50, 50);
    CHECK(HELD(false, false, false), "throttle stuck after the finger was lifted");
    touch(0, 100, 80);
    run(100, 50);
    touch_dead = true;
    run(XGIO_TOUCH_LOST_MS, 50);
    CHECK(HELD(false, false, false), "throttle stuck on bus errors");
    // a long frame alone lets nothing go: the controller has a report waiting after it
    idle();
    touch(0, 100, 80);
    run(100, 50);
    run(3000, 3000);
    CHECK(HELD(true, false, false), "throttle lost over a frame of 3 s");
    idle();
    TELL("game_io touch: zones, two fingers, sliding, lost reports (%d polls)\n", touch_polls);
}

static void turn(int d) { turned += d; }

static void test_steering(void) {
    // a detent: XGIO_STEER_MS of steering, the same way as the knob, at any frame rate
    for (uint32_t every = 5; every <= 50; every += 5) {
        idle();
        turn(1);
        run(1000, every);
        CHECK(steered >= XGIO_STEER_MS && steered < XGIO_STEER_MS + every, "a detent steers %u ms at %u ms a frame", (unsigned)steered, (unsigned)every);
        CHECK(!in.steer && detents == 1, "a detent: %d at the end, %d detents", in.steer, detents);
    }
    // two frames from 50 to 99 ms each, what the car needs to answer evenly (xb_game_io.h)
    for (uint32_t every = 50; every < 100; every += 7) {
        idle();
        turn(-1);
        run(700, every);
        CHECK(steered == 2 * every, "a detent steers %u ms at %u ms a frame, want 2 frames", (unsigned)steered, (unsigned)every);
    }
    // the way, and at once
    idle();
    turn(1); now += 50; poll();
    CHECK(in.steer == 1 && in.detents == 1, "clockwise: %d", in.steer);
    turn(-1); now += 50; poll();
    CHECK(in.steer == -1 && in.detents == -1, "one detent back: %d", in.steer);
    run(XGIO_STEER_MS - 50, 50);
    CHECK(in.steer == -1, "the detent back is over too early");
    run(50, 50);
    CHECK(in.steer == 0, "the detent back steers on");
    // more detents, more time; no more than XGIO_STEER_MAX_MS after the last
    idle(); turn(3); run(1500, 10);
    CHECK(steered == 3 * XGIO_STEER_MS, "3 detents at once steer %u ms", (unsigned)steered);
    idle(); turn(25); run(1500, 10);
    CHECK(steered == XGIO_STEER_MAX_MS, "25 detents at once steer %u ms", (unsigned)steered);
    // a twist of 7 detents, 40 ms apart, a new grip for 350 ms, another: the wheels never go straight
    idle();
    int gaps = 0;
    for (int twist = 0; twist < 3; twist++) {
        for (int i = 0; i < 7; i++) { turn(1); run(40, 10); gaps += steered < 40; }
        if (twist < 2) { run(350, 10); gaps += steered < 350; }
    }
    CHECK(!gaps, "turning on and on: %d gaps in the steering", gaps);
    run(1500, 10);
    CHECK(steered < XGIO_STEER_MAX_MS, "steers %u ms after the last twist", (unsigned)steered);
    // slow turning: separate corrections, each its own pulse
    idle();
    uint32_t sum = 0;
    for (int i = 0; i < 5; i++) { turn(1); run(300, 10); sum += steered; }
    CHECK(sum == 5 * XGIO_STEER_MS, "5 slow detents steer %u ms", (unsigned)sum);
    // a detent back drops a long steering at once
    idle(); turn(8); run(60, 20); turn(-1); run(20, 20);
    CHECK(in.steer == -1, "8 detents, then one back: %d", in.steer);
    run(1000, 10);
    CHECK(steered < XGIO_STEER_MS, "... and steers %u ms more", (unsigned)steered);
    // a pulse across the clock's wrap
    idle();
    now = 0u - 30; turn(1); run(300, 10);
    CHECK(steered == XGIO_STEER_MS, "across the clock's wrap a detent steers %u ms", (unsigned)steered);
    // xgio_init() lets everything go
    idle();
    touch(0, 100, 80); turn(4); run(50, 50);
    CHECK(in.accelerate && in.steer == 1, "throttle %d, steering %d before xgio_init()", in.accelerate, in.steer);
    touch_mute = true;
    xgio_init();
    run(50, 50);
    CHECK(!in.accelerate && !in.steer, "throttle %d, steering %d after xgio_init()", in.accelerate, in.steer);
    // the menu box: turns move in it and do not steer, nor after it
    idle();
    turn(4); now += 50; poll();
    CHECK(in.steer == 1, "4 detents: %d", in.steer);
    xgio_message_box("PAUSE", pause_lines, 3, 0);
    turn(2); now += 50; poll();
    CHECK(in.steer == 0 && in.detents == 2, "in the menu: steer %d, %d detents", in.steer, in.detents);
    static const uint8_t dot[4] = { 0 };
    xgio_present(dot, 2, 2, 2);
    run(300, 50);
    CHECK(steered == 0, "after the menu: steers %u ms", (unsigned)steered);
    turn(500); now += 50; poll();
    CHECK(in.detents == 127, "500 detents: %d", in.detents);
    idle();
    TELL("game_io steering: %d ms a detent, at most %d ms after the last, the other way at once\n", XGIO_STEER_MS, XGIO_STEER_MAX_MS);
}

static void test_knob(void) {
    // the handbrake: while the knob is down; letting go is a click
    idle();
    press(true); run(50, 50);
    CHECK(in.handbrake, "no handbrake with the knob down");
    run(1950, 50);
    CHECK(in.handbrake && !menus && !clicks, "2 s down: handbrake %d, %d menus, %d clicks", in.handbrake, menus, clicks);
    press(false); run(50, 50);
    CHECK(!in.handbrake && clicks == 1 && !menus, "let go: handbrake %d, %d clicks, %d menus", in.handbrake, clicks, menus);
    run(1000, 50);
    CHECK(clicks == 1, "one press, %d clicks", clicks);

    // held 4 s: the menu once, the handbrake lets go, the release is no click
    idle();
    press(true); run(XGIO_MENU_MS, 50); // down since the first poll
    CHECK(in.handbrake && !menus, "just under 4 s: handbrake %d, %d menus", in.handbrake, menus);
    run(50, 50);
    CHECK(in.menu && !in.handbrake && menus == 1, "4 s: menu %d, handbrake %d", in.menu, in.handbrake);
    run(6000, 50);
    CHECK(menus == 1 && !in.handbrake && !in.menu, "10 s: %d menus, handbrake %d", menus, in.handbrake);
    press(false); run(500, 50);
    CHECK(!clicks, "the release after the menu: %d clicks", clicks);
    // then a click selects, and another 4 s are another menu
    press(true); run(100, 50); press(false); run(100, 50);
    CHECK(clicks == 1 && menus == 1, "a click in the menu: %d clicks, %d menus", clicks, menus);
    press(true); run(4500, 50); press(false); run(100, 50);
    CHECK(clicks == 1 && menus == 2, "held again: %d clicks, %d menus", clicks, menus);

    // to the millisecond
    idle();
    press(true); run(XGIO_MENU_MS, 1); // the first poll saw it 1 ms after the start
    CHECK(!menus && in.handbrake, "%d ms down: %d menus", XGIO_MENU_MS - 1, menus);
    run(1, 1);
    CHECK(in.menu && !in.handbrake, "%d ms down: no menu", XGIO_MENU_MS);

    // contacts that bounce for 5 ms under fast polls (a menu's loop): one press, one click
    idle();
    for (int i = 0; i < 6; i++) { press(i & 1); run(1, 1); }
    press(true); run(200, 1);
    CHECK(in.handbrake && !clicks, "a bouncing press: handbrake %d, %d clicks", in.handbrake, clicks);
    for (int i = 0; i < 6; i++) { press(!(i & 1)); run(1, 1); }
    press(false); run(200, 1);
    CHECK(clicks == 1, "a bouncing release: %d clicks", clicks);

    // steering with the handbrake on
    idle();
    press(true); turn(1); run(50, 50);
    CHECK(in.handbrake && in.steer == 1, "handbrake %d and steering %d together", in.handbrake, in.steer);

    // a press going on at xgio_init() does nothing, nor its release; turns before it are dropped
    idle();
    press(true); turn(5);
    xgio_init();
    run(5000, 50);
    press(false); run(100, 50);
    CHECK(!menus && !clicks && !detents, "pressed before the start: %d menus, %d clicks, %d detents", menus, clicks, detents);
    press(true); run(50, 50);
    CHECK(in.handbrake, "the next press is the handbrake");
    idle();
    TELL("game_io knob: handbrake, menu once after %d ms, clicks, bouncing contacts\n", XGIO_MENU_MS);
}

// ---------------------------------------------------------------------------

static void shot(const char *path) {
    static uint8_t p[120][192];
    xgio_hud_t h = { .clock_ms = 83456, .credits = 12500, .laps = 1, .laps_total = 4, .peds = 17, .peds_total = 135,
                     .speed = 124, .damage = 38, .rivals = 2, .message = "RECOVERY COSTS 500 CREDITS" };
    for (int y = 0; y < 120; y++)
        for (int x = 0; x < 192; x++) p[y][x] = (uint8_t)(x + y);
    xgio_init();
    xgio_present(&p[0][0], 192, 120, 192);
    xgio_present(&p[0][0], 192, 120, 192);
    xgio_hud(&h);
    xgio_message_box("PAUSE", pause_lines, 3, 1);
    save_ppm(path);
}

int main(int argc, char **argv) {
    static const uint32_t starts[] = { 0, 0xFFFFFFFFu - 40000u }; // and across the clock's wrap (49 days)
    press(false);
    test_picture();
    test_changes();
    test_hud();
    test_box();
    for (int i = 0; i < 2; i++) {
        now = starts[i];
        test_touch();
        test_steering();
        test_knob();
        told = true;
    }
    if (argc > 1) shot(argv[1]);
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("OK: game_io %s%s\n", scale_name[XGIO_SCALE], XGIO_INTERLACE ? " interlaced" : "");
    return 0;
}
