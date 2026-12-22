/*
 * prusa_carma on the printer: picture, HUD, menu box and controls; what they do and the switches:
 * xb_game_io.h. Tests: tools/unit_test/game_io_test.c (make unit-test).
 *
 * The display's SPI sets the pace: 3 bytes a pixel at 42 MHz, 0.57 us (platform/xbuddy/lcd.c). The
 * CPU needs ~6 % of that to convert a picture's pixels, into one buffer while the DMA sends the
 * other; the end of each transfer interrupts the game for that (xgio_dma_irq()), which computes on
 * meanwhile.
 */
#include "xb_game_io.h"

#include <stdlib.h>
#include <string.h>

#include "board.h" /* the knob's button */
/* by path: Dethrace has an input.h of its own on the game's include path */
#include "../platform/xbuddy/input.h"
#include "../platform/xbuddy/lcd.h"
#include "../platform/xbuddy/touch.h"

#if XGIO_SCALE == 1
#define ZOOMED(n) (n)
#define UNZOOMED(n) (n)
#elif XGIO_SCALE == 2
#define ZOOMED(n) ((n) * 2)
#define UNZOOMED(n) ((n) / 2)
#elif XGIO_SCALE == 3
#define ZOOMED(n) ((n) / 2 * 3)
#define UNZOOMED(n) ((n) / 3 * 2)
#else
#error "XGIO_SCALE: 1 = 1:1, 2 = 2x, 3 = 1.5x"
#endif

#if XGIO_PIECE < 6 || XGIO_PIECE % 6 != 0
#error "XGIO_PIECE: a multiple of 6"
#endif

#define BLACK 0x000000

/* --------------------------------------------------------------------------------------- */
/* Picture                                                                                  */
/* --------------------------------------------------------------------------------------- */

/* 0x00RRGGBB is B, G, R in memory: the bytes the display takes, of which it uses the top 6 bits */
static uint32_t palette[256];
static uint8_t piece[2][XGIO_PIECE * 3 + 4]; /* the DMA's: SRAM, not CCM; + 4: put_pixel() */
static bool interlace = XGIO_INTERLACE;
static bool odd_rows;                        /* interlaced: the next picture's rows */

/* What the display shows, by pieces of the picture: a hash of each piece's pixels, 0: not known. A
 * whole push sends of each row only what is between its first and its last changed piece. */
#define SEEN_PIECE 48
#if XGIO_SCALE == 2
#define SEEN_ROWS 120
#define SEEN_COLUMNS (192 / SEEN_PIECE)
static uint16_t seen[SEEN_ROWS][SEEN_COLUMNS];
static uint8_t seen_refresh; /* a row a push is sent whatever its hashes say: two may be alike */
#endif

static void forget_picture(void) {
#if XGIO_SCALE == 2
    memset(seen, 0, sizeof seen);
#endif
}

/* The push going on (xgio_push()): one piece is sent while the next one waits converted */
static struct {
    const uint8_t* pixels;
    int pitch;
    int16_t left, top, w, h; /* on the display */
    int16_t from, to;        /* the part of the row that is sent, in source pixels */
    int16_t x, y;            /* the piece waiting: x in source pixels, y in display rows */
    int16_t n;               /* its source pixels; 0: nothing left to send */
    uint8_t step, buf;
    uint8_t window; /* the piece waiting begins a window of so many display rows; 0: no new one */
    bool changes;   /* only what changed */
    volatile bool active;
} push;

/* The menu box on the display (xgio_message_box()) */
static struct {
    uint32_t text; /* hash of its texts */
    uint16_t w, h;
    int16_t selected;
    bool shown;
} box;

void xgio_set_palette(const uint32_t rgb[256]) {
    int i;
    xgio_wait();
    for (i = 0; i < 256; i++) {
        const uint32_t c = rgb[i] & 0xFCFCFC;
        if (palette[i] != c) {
            palette[i] = c;
            forget_picture(); /* the same pixels in other colours */
        }
    }
}

/* One store of 4 bytes, the last of which the next pixel overwrites */
static inline uint8_t* put_pixel(uint8_t* d, uint32_t c) {
    memcpy(d, &c, 4);
    return d + 3;
}

#if XGIO_SCALE == 3
static inline uint32_t mean(uint32_t a, uint32_t b) {
    return (a & b) + (((a ^ b) >> 1) & 0x7F7F7F);
}
#endif

/* n source pixels of display row y into d. x: the first one; n is even at 1.5x. */
static void zoom_pixels(uint8_t* d, const uint8_t* pixels, int pitch, int x, int y, int n) {
#if XGIO_SCALE == 3
    /* three rows of two: the upper, the mean of both, the lower */
    const uint8_t* s = pixels + (y / 3 * 2 + (y % 3 == 2)) * pitch + x;
    const uint8_t* below = y % 3 == 1 ? s + pitch : NULL;

    for (; n > 0; n -= 2) {
        uint32_t a = palette[*s++], b = palette[*s++];
        if (below != NULL) {
            a = mean(a, palette[*below++]);
            b = mean(b, palette[*below++]);
        }
        d = put_pixel(d, a);
        d = put_pixel(d, mean(a, b));
        d = put_pixel(d, b);
    }
#else
    const uint8_t* s = pixels + UNZOOMED(y) * pitch + x;

    for (; n > 0; n--) {
        const uint32_t c = palette[*s++];
        d = put_pixel(d, c);
#if XGIO_SCALE == 2
        d = put_pixel(d, c);
#endif
    }
#endif
}

/* From display row push.y on, the next one with something to send */
static void push_row(void) {
#if XGIO_SCALE == 2
    if (push.changes && !(push.y & 1)) { /* a source row's two display rows are one window */
        for (; push.y < push.h; push.y += 2) {
            const int row = push.y / 2;
            const uint8_t* s = push.pixels + row * push.pitch;
            int i, first = -1, last = 0;
            for (i = 0; i * SEEN_PIECE < push.w / 2; i++) {
                uint32_t h = 0;
                int k;
                for (k = 0; k < SEEN_PIECE; k += 4, s += 4) {
                    uint32_t four;
                    memcpy(&four, s, 4);
                    h = ((h << 7 | h >> 25) ^ four) * 0x9E3779B1u;
                }
                h = h >> 16 != 0 ? h >> 16 : 1;
                if (h != seen[row][i]) {
                    seen[row][i] = (uint16_t)h;
                    first = first < 0 ? i : first;
                    last = i;
                }
            }
            if (first >= 0) {
                push.from = (int16_t)(first * SEEN_PIECE);
                push.to = (int16_t)((last + 1) * SEEN_PIECE);
                push.window = 2;
                break;
            }
        }
    }
#endif
    push.x = push.from;
    if (push.step == 2) {
        push.window = 1;
    }
}

static void push_convert(void) {
    push.n = 0;
    if (push.y < push.h) {
        push.n = (int16_t)(push.to - push.x);
        if (push.n > UNZOOMED(XGIO_PIECE)) {
            push.n = UNZOOMED(XGIO_PIECE);
        }
        zoom_pixels(piece[push.buf], push.pixels, push.pitch, push.x, push.y, push.n);
    }
}

/* The display is free: sends the piece waiting and converts the one after it meanwhile. */
static void push_next(void) {
    if (push.n == 0) {
        lcd_end_write();
        push.active = false;
        return;
    }
    if (push.window != 0) {
        lcd_set_window(push.left + ZOOMED(push.x), push.top + push.y, ZOOMED(push.to - push.x), push.window);
        push.window = 0;
    }
    lcd_write_bytes_dma(piece[push.buf], ZOOMED(push.n) * 3);
    push.buf ^= 1;
    push.x += push.n;
    if (push.x >= push.to) {
        push.y += push.step;
        push_row();
    }
    push_convert();
}

#if XGIO_IRQ
void DMA2_Stream5_IRQHandler(void); /* platform/xbuddy/lcd.c */

void xgio_dma_irq(void) {
    DMA2_Stream5_IRQHandler();
    /* not for a transfer that lcd_wait_dma() has already seen the end of: the next one runs */
    if (push.active && !(DMA2_Stream5->CR & DMA_SxCR_EN)) {
        push_next();
    }
}

void xgio_wait(void) {
    const uint32_t t0 = g_ms;
    while (push.active && g_ms - t0 < 200) {
        board_kick_watchdog();
    }
    if (push.active) { /* no interrupt came: without it */
        NVIC_DisableIRQ(DMA2_Stream5_IRQn);
        while (push.active) {
            push_next();
        }
        NVIC_EnableIRQ(DMA2_Stream5_IRQn);
    }
}

void xgio_stop(void) {
    NVIC_DisableIRQ(DMA2_Stream5_IRQn);
    push.active = false;
    lcd_wait_dma();
}
#else
void xgio_wait(void) {
    while (push.active) {
        push_next();
    }
}
#endif

void xgio_push(const uint8_t* pixels, int width, int height, int pitch) {
    bool interlaced;
    int w, h;

    xgio_wait();
    interlaced = interlace && !box.shown;
    if (width > UNZOOMED(LCD_W)) {
        pixels += (width - UNZOOMED(LCD_W)) / 2;
        width = UNZOOMED(LCD_W);
    }
    if (height > UNZOOMED(LCD_H)) {
        pixels += (height - UNZOOMED(LCD_H)) / 2 * pitch;
        height = UNZOOMED(LCD_H);
    }
    w = ZOOMED(width);
    h = ZOOMED(height);
    if (w <= 0 || h <= 0) {
        return;
    }
    push.left = (int16_t)((LCD_W - w) / 2);
    push.top = (int16_t)((LCD_H - h) / 2);
    if (box.shown) {
        if (box.w > w || box.h > h) {
            lcd_fill((LCD_W - box.w) / 2, (LCD_H - box.h) / 2, box.w, box.h, BLACK);
        }
        box.shown = false;
        forget_picture();
    }
    push.pixels = pixels;
    push.pitch = pitch;
    push.w = (int16_t)w;
    push.h = (int16_t)h;
    push.from = 0;
    push.to = (int16_t)UNZOOMED(w);
    push.y = interlaced && odd_rows;
    push.step = interlaced ? 2 : 1;
    push.window = 0;
    push.changes = false;
    odd_rows = !odd_rows;
#if XGIO_SCALE == 2
    if (!interlaced && width == SEEN_COLUMNS * SEEN_PIECE && height == SEEN_ROWS) {
        push.changes = true;
        seen_refresh = (uint8_t)((seen_refresh + 1) % SEEN_ROWS);
        memset(seen[seen_refresh], 0, sizeof seen[0]);
    } else {
        forget_picture();
    }
#endif
    if (!interlaced && !push.changes) {
        lcd_set_window(push.left, push.top, w, h);
    }
    push_row();
    push_convert();
#if XGIO_IRQ
    NVIC_DisableIRQ(DMA2_Stream5_IRQn); /* a piece sent before the next one is converted */
    NVIC_ClearPendingIRQ(DMA2_Stream5_IRQn);
    push.active = true;
    push_next();
    NVIC_EnableIRQ(DMA2_Stream5_IRQn);
#else
    push.active = true;
    push_next();
#endif
}

void xgio_interlace(bool on) {
    xgio_wait();
    interlace = on;
    forget_picture();
}

bool xgio_interlaced(void) {
    return interlace;
}

void xgio_present(const uint8_t* pixels, int width, int height, int pitch) {
    xgio_push(pixels, width, height, pitch);
    xgio_wait();
}

/* --------------------------------------------------------------------------------------- */
/* HUD                                                                                      */
/* --------------------------------------------------------------------------------------- */

#define CHAR_W 6 /* lcd_text()'s cell at scale 1: a 5x7 character and its gaps */
#define CHAR_H 8
#define MESSAGE_COLUMNS (LCD_W / (2 * CHAR_W))

/* The characters on the display, 0: nothing drawn there yet */
static struct {
    char time[7], laps[5], peds[7], credits[7], rivals[2], speed[3], damage[3];
    char message[2][MESSAGE_COLUMNS];
} shown;

enum { LEFT, CENTRE, RIGHT };

typedef struct {
    uint16_t x, y;
    uint8_t scale, align;
    uint32_t colour;
    const char* label; /* small, above it */
    char* shown;
    uint8_t columns;
} hud_field_t;

#define ON_DISPLAY(field) shown.field, sizeof shown.field

/* In the margins that a 384x240 picture leaves: 40 rows above and below, 48 columns at each side.
 * The left one stays free: the thumb on the pedals covers it. */
static const hud_field_t hud_laps = { 8, 17, 2, LEFT, 0xFFFFFF, "LAPS", ON_DISPLAY(laps) };
static const hud_field_t hud_peds = { 84, 17, 2, LEFT, 0xFFFFFF, "PEDS", ON_DISPLAY(peds) };
static const hud_field_t hud_time = { 177, 9, 3, LEFT, 0xFFC000, NULL, ON_DISPLAY(time) };
static const hud_field_t hud_credits = { 318, 17, 2, LEFT, 0xFFFFFF, "CREDITS", ON_DISPLAY(credits) };
static const hud_field_t hud_rivals = { 438, 17, 2, LEFT, 0xFFFFFF, "RIVALS", ON_DISPLAY(rivals) };
static const hud_field_t hud_speed = { 438, 77, 2, RIGHT, 0xFFFFFF, "KM/H", ON_DISPLAY(speed) };
static const hud_field_t hud_damage = { 438, 181, 2, RIGHT, 0xFFFFFF, "DAMAGE", ON_DISPLAY(damage) };
static const hud_field_t hud_message[2] = {
    { 0, 283, 2, CENTRE, 0xFFFF00, NULL, ON_DISPLAY(message[0]) },
    { 0, 301, 2, CENTRE, 0xFFFF00, NULL, ON_DISPLAY(message[1]) },
};

/* The field shows the n characters at s, spaces around them: draws those that are not there yet. */
static void hud_put(const hud_field_t* f, const char* s, int n) {
    int i, first;

    if (n > f->columns) {
        n = f->columns;
    }
    first = (f->columns - n) * f->align / 2;
    if (f->label != NULL && f->shown[0] == 0) {
        lcd_text(f->x, f->y - 12, f->label, 0xA0A0A0, BLACK, 1);
    }
    for (i = 0; i < f->columns; i++) {
        char c[2] = " ";
        if (i >= first && i < first + n && (unsigned char)s[i - first] > ' ') {
            c[0] = s[i - first];
        }
        if (c[0] != f->shown[i]) {
            f->shown[i] = c[0];
            lcd_text(f->x + i * f->scale * CHAR_W, f->y, c, f->colour, BLACK, f->scale);
        }
    }
}

/* v in decimal, at least `digits` of them, to s; returns the end. (No sprintf: every frame formats
 * all fields, and the module does not tie the image to the printf family.) */
static char* put_number(char* s, uint32_t v, int digits) {
    char t[10];
    int n = 0;

    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v != 0 || n < digits);
    while (n > 0) {
        *s++ = t[--n];
    }
    return s;
}

static void hud_put_number(const hud_field_t* f, uint32_t v, const char* unit) {
    char s[12], *e = put_number(s, v, 1);
    if (*unit != '\0') {
        *e++ = *unit;
    }
    hud_put(f, s, (int)(e - s));
}

/* "done/total"; where that does not fit the field, only what is done */
static void hud_put_ratio(const hud_field_t* f, uint32_t done, uint32_t total) {
    char s[24], *e = put_number(s, done, 1), *all = e;
    *all++ = '/';
    all = put_number(all, total, 1);
    hud_put(f, s, (int)((all - s <= f->columns ? all : e) - s));
}

/* One row, or two when it is longer: broken at the last space that lets the rest fit the second */
static void hud_put_message(const char* s) {
    int n = 0, end, next;

    while (n < XGIO_MESSAGE_MAX && s[n] != '\0') {
        n++;
    }
    end = next = n;
    if (n > MESSAGE_COLUMNS) {
        const int least = n - MESSAGE_COLUMNS - 1;
        end = MESSAGE_COLUMNS;
        while (end >= least && s[end] != ' ') {
            end--;
        }
        if (end >= least) {
            next = end + 1;
        } else {
            end = next = MESSAGE_COLUMNS; /* one long word */
        }
    }
    hud_put(&hud_message[0], s, end);
    hud_put(&hud_message[1], s + next, n - next);
}

/* Blood on the frame: the margins are drawn once, so what lands there stays for the whole race and
 * costs nothing after. Only the parts no HUD field uses. */
static uint32_t gore_random(uint32_t n) {
    static uint32_t s = 0x9E3779B9u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s % n;
}

static void gore_fill(int x, int y, int w, int h, int left, int bottom, uint32_t colour) {
    /* within its 48 columns and above `bottom` */
    if (x < left) {
        w -= left - x;
        x = left;
    }
    if (x + w > left + 48) {
        w = left + 48 - x;
    }
    if (y + h > bottom) {
        h = bottom - y;
    }
    if (w > 0 && h > 0) {
        lcd_fill((uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h, colour);
    }
}

static void gore_splash(void) {
    static const struct {
        uint16_t left, top, bottom;
    } areas[] = { { 0, 42, 278 }, { 432, 98, 164 }, { 432, 200, 278 }, { 0, 42, 278 } };
    static const uint32_t reds[] = { 0x5D0303, 0x930202, 0xC90101, 0x930202 };
    const uint32_t a = gore_random(4), red = reds[gore_random(4)];
    const int left = areas[a].left, bottom = areas[a].bottom;
    const int r = 3 + (int)gore_random(6), x = left + (int)gore_random(48);
    const int y = areas[a].top + r + (int)gore_random((uint32_t)(bottom - areas[a].top - 2 * r));
    int i;

    /* a blot of three boxes, a run below it, drops around */
    gore_fill(x - r, y - r / 2, 2 * r, r, left, bottom, red);
    gore_fill(x - r / 2, y - r, r, 2 * r, left, bottom, red);
    gore_fill(x - r * 3 / 4, y - r * 3 / 4, r * 3 / 2, r * 3 / 2, left, bottom, red);
    gore_fill(x - 1, y, 2 + r / 4, r + (int)gore_random(36), left, bottom, red);
    for (i = 0; i < 4; i++) {
        const int d = 2 + (int)gore_random(3), dy = y + (int)gore_random((uint32_t)(5 * r)) - 2 * r;
        gore_fill(x + (int)gore_random((uint32_t)(6 * r)) - 3 * r, dy < areas[a].top ? areas[a].top : dy, d, d, left, bottom, red);
    }
}

static uint32_t bled; /* for that many pedestrians */

void xgio_hud(const xgio_hud_t* hud) {
    const bool message = hud->message != NULL
        && (hud->message_until == 0 || (int32_t)(hud->message_until - hud->now_ms) > 0);
    const bool debt = hud->credits < 0;
    const uint32_t credits = debt ? 0u - (uint32_t)hud->credits : (uint32_t)hud->credits;
    const uint32_t most = debt ? 999999 : 9999999; /* that fits */
    uint32_t t = hud->clock_ms / 100;
    char s[16], *e;

    if (t > 9999 * 600 + 599) {
        t = 9999 * 600 + 599;
    }
    e = put_number(s, t / 600, 2);
    *e++ = ':';
    e = put_number(e, t / 10 % 60, 2);
    if (t < 100 * 600) { /* later there is no room for it */
        *e++ = '.';
        e = put_number(e, t % 10, 1);
    }
    hud_put(&hud_time, s, (int)(e - s));

    e = s;
    if (debt) {
        *e++ = '-';
    }
    e = put_number(e, credits < most ? credits : most, 1);
    hud_put(&hud_credits, s, (int)(e - s));

    hud_put_ratio(&hud_laps, hud->laps, hud->laps_total);
    hud_put_ratio(&hud_peds, hud->peds, hud->peds_total);
    if (hud->peds > bled) {
        int n = 3; /* a frame shows one kill or two, rarely more */
        while (n-- > 0) {
            gore_splash();
        }
        bled = hud->peds;
    }
    hud_put_number(&hud_speed, hud->speed > 999 ? 999 : hud->speed, "");
    hud_put_number(&hud_damage, hud->damage > 99 ? 99 : hud->damage, "%");
    hud_put_number(&hud_rivals, hud->rivals > 99 ? 99 : hud->rivals, "");
    hud_put_message(message ? hud->message : "");
}

/* --------------------------------------------------------------------------------------- */
/* Menu box                                                                                 */
/* --------------------------------------------------------------------------------------- */

#define BOX_TEXT 28 /* characters a line, and 9 lines: within 384x240, clear of the HUD */
#define BOX_LINES 9
#define BOX_EDGE 4
#define BOX_TITLE_H 30
#define BOX_LINE_H 20
#define BOX_COLOUR 0x202020
#define BOX_MARK 0xFFC000 /* the title, the edge, the selected line's bar */

static int text_length(const char* s) {
    int n = 0;
    while (s != NULL && n < BOX_TEXT && s[n] != '\0') {
        n++;
    }
    return n;
}

/* The text centred in the box, y rows below its top */
static void box_text(int y, const char* s, uint32_t colour, uint32_t back) {
    char t[BOX_TEXT + 1];
    const int n = text_length(s);

    memcpy(t, n > 0 ? s : "", (size_t)n);
    t[n] = '\0';
    lcd_text((LCD_W - n * 2 * CHAR_W) / 2, (LCD_H - box.h) / 2 + y, t, colour, back, 2);
}

static uint32_t hash_text(uint32_t h, const char* s) { /* FNV-1a, the end included */
    do {
        h = (h ^ (s != NULL ? (unsigned char)*s : 0u)) * 16777619u;
    } while (s != NULL && *s++ != '\0');
    return h;
}

void xgio_message_box(const char* title, const char* const* lines, int n, int selected) {
    uint32_t text = hash_text(2166136261u, title);
    int i, columns = text_length(title);
    bool all;

    xgio_wait();
    if (n > BOX_LINES) {
        n = BOX_LINES;
    }
    for (i = 0; i < n; i++) {
        const int c = text_length(lines[i]);
        columns = c > columns ? c : columns;
        text = hash_text(text, lines[i]);
    }
    all = !box.shown || box.text != text;
    if (all) {
        if (box.shown) { /* another box: what was under it is gone */
            lcd_fill((LCD_W - box.w) / 2, (LCD_H - box.h) / 2, box.w, box.h, BLACK);
        }
        box.shown = true;
        box.text = text;
        box.w = (uint16_t)((columns + 2) * 2 * CHAR_W + 2 * BOX_EDGE);
        box.h = (uint16_t)(BOX_TITLE_H + n * BOX_LINE_H + 6 + 2 * BOX_EDGE);
        lcd_fill((LCD_W - box.w) / 2, (LCD_H - box.h) / 2, box.w, box.h, BOX_MARK);
        lcd_fill((LCD_W - box.w) / 2 + BOX_EDGE, (LCD_H - box.h) / 2 + BOX_EDGE, box.w - 2 * BOX_EDGE,
            box.h - 2 * BOX_EDGE, BOX_COLOUR);
        box_text(BOX_EDGE + 7, title, BOX_MARK, BOX_COLOUR);
    }
    for (i = 0; i < n; i++) {
        const bool mark = i == selected;
        if (all || mark != (i == box.selected)) {
            const int y = BOX_EDGE + BOX_TITLE_H + i * BOX_LINE_H;
            const uint32_t back = mark ? BOX_MARK : BOX_COLOUR;
            lcd_fill((LCD_W - box.w) / 2 + BOX_EDGE, (LCD_H - box.h) / 2 + y, box.w - 2 * BOX_EDGE,
                BOX_LINE_H, back);
            box_text(y + 2, lines[i], mark ? BLACK : 0xFFFFFF, back);
        }
    }
    box.selected = (int16_t)selected;
}

/* --------------------------------------------------------------------------------------- */
/* Controls                                                                                 */
/* --------------------------------------------------------------------------------------- */

#define DEBOUNCE_MS 20     /* the button changes at once, then not again for this long */
#define SAME_FINGER_PX 120 /* further from one report to the next: lifted and down again between them */

enum { PEDALS, RECOVER, REPAIR };

typedef struct {
    int16_t x, y;
    uint8_t id, job;
} finger_t;

static finger_t fingers[2];
static uint8_t finger_count;
static uint32_t touch_ms; /* the last answer of the touch controller */
static uint32_t report_ms; /* the last report */
static uint32_t silent_ms; /* the longest a finger was down without a report */
static uint32_t touch_errors;

static bool knob_down, knob_done; /* done: this press does nothing more */
static uint32_t knob_ms;          /* since when it is up or down */

static int8_t steer;
static uint32_t steer_until;

static bool knob_pressed(void) {
    return !pin_read(GPIOG, 3);
}

static void read_touch(xgio_input_t* in, uint32_t now_ms) {
    touch_point_t at[2];
    const int n = touch_poll(at, 2);
    int i, k;

    if (n >= 0) {
        finger_t down[2];
        for (i = 0; i < n; i++) {
            finger_t* f = &down[i];
            f->id = at[i].id;
            f->x = (int16_t)at[i].x;
            f->y = (int16_t)at[i].y;
            for (k = 0; k < finger_count; k++) {
                if (fingers[k].id == f->id && abs(fingers[k].x - f->x) + abs(fingers[k].y - f->y) <= SAME_FINGER_PX) {
                    break;
                }
            }
            if (k < finger_count) {
                f->job = fingers[k].job;
            } else { /* it has just come down */
                f->job = f->x < LCD_W / 2 ? PEDALS : f->y < LCD_H / 2 ? RECOVER : REPAIR;
                in->recover |= f->job == RECOVER;
            }
        }
        memcpy(fingers, down, (size_t)n * sizeof down[0]);
        if (finger_count > 0 && now_ms - report_ms > silent_ms) {
            silent_ms = now_ms - report_ms;
        }
        finger_count = (uint8_t)n;
        report_ms = touch_ms = now_ms;
    } else if (n == -2) { /* nothing new: what is held stays held */
        touch_ms = now_ms;
    } else {
        touch_errors++;
        if (now_ms - touch_ms >= XGIO_TOUCH_LOST_MS) {
            finger_count = 0;
        }
    }
    for (i = 0; i < finger_count; i++) {
        if (fingers[i].job == PEDALS) {
            if (fingers[i].y < LCD_H / 2) {
                in->accelerate = true;
            } else {
                in->brake = true;
            }
        } else if (fingers[i].job == REPAIR) {
            in->repair = true;
        }
    }
}

void xgio_touch_stats(uint32_t* silent, uint32_t* errors) {
    *silent = silent_ms;
    *errors = touch_errors;
}

static void read_knob(xgio_input_t* in, uint32_t now_ms) {
    const bool pressed = knob_pressed();
    int turned = input_take_detents(); /* + = clockwise = right */

    if (pressed != knob_down && now_ms - knob_ms >= DEBOUNCE_MS) {
        knob_down = pressed;
        knob_ms = now_ms;
        if (pressed) {
            knob_done = false;
        } else if (!knob_done) {
            in->click = true;
        }
    }
    if (knob_down && !knob_done) {
        if (now_ms - knob_ms >= XGIO_MENU_MS) {
            knob_done = true;
            in->menu = true;
        } else {
            in->handbrake = true;
        }
    }

    if (steer != 0 && (int32_t)(steer_until - now_ms) <= 0) {
        steer = 0;
    }
    if (box.shown) {
        steer = 0;
    } else if (turned != 0) {
        const int8_t way = turned > 0 ? 1 : -1;
        int32_t left = way == steer ? (int32_t)(steer_until - now_ms) : 0;
        left += abs(turned) * XGIO_STEER_MS;
        steer = way;
        steer_until = now_ms + (uint32_t)(left < XGIO_STEER_MAX_MS ? left : XGIO_STEER_MAX_MS);
    }
    in->steer = steer;
    in->detents = (int8_t)(turned > 127 ? 127 : turned < -127 ? -127 : turned);
}

void xgio_input(xgio_input_t* in, uint32_t now_ms) {
    memset(in, 0, sizeof *in);
    read_touch(in, now_ms);
    read_knob(in, now_ms);
}

/* --------------------------------------------------------------------------------------- */

void xgio_init(void) {
    xgio_wait();
    lcd_fill(0, 0, LCD_W, LCD_H, BLACK);
    memset(&shown, 0, sizeof shown);
    forget_picture();
    bled = 0; /* a clean frame */
    box.shown = false;
    finger_count = 0;
    knob_down = knob_pressed();
    knob_done = true;
    steer = 0;
    (void)input_take_detents();
}
