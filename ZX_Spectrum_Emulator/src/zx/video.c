// Spectrum screen renderer. See video.h.
#include "video.h"

#include <string.h>

#include "zx.h"

#define BYTES_PX 3
#define ROW_BYTES (VID_W * BYTES_PX)

// Bands: 8 top border bands of 2 rows, 96 picture bands of 3 rows (2 Spectrum lines),
// 8 bottom border bands of 2 rows.
#define N_TOP  8
#define N_PIC  96
#define N_BOT  8
#define N_BANDS (N_TOP + N_PIC + N_BOT)

static uint8_t buf[2][3 * ROW_BYTES];

// What the display shows now
static uint8_t sh_bitmap[192][32];
static uint8_t sh_attr[N_PIC][32];
static uint8_t sh_border[VID_H];
static uint8_t sh_flash[N_PIC];
static bool force[N_BANDS];

static volatile uint8_t row_border[VID_H]; // wanted border colour per display row
static volatile uint8_t flash_phase;

static uint8_t pal[16][3];
static uint8_t mix[16][16][3];
static bool smooth = true;
static uint16_t clip_end = VID_H;

// pipeline
static volatile bool running;
static volatile bool rescan;
static volatile bool stopping;
static int cur_band;       // next band to look at
static int ready_band = -1; // rendered into buf[ready_buf], waiting to be sent
static uint8_t ready_buf;
static uint8_t send_buf;

// ---------------------------------------------------------------------------

static void band_rows(int band, uint16_t *y, uint16_t *h) {
    if (band < N_TOP) {
        *y = (uint16_t)(band * 2);
        *h = 2;
    } else if (band < N_TOP + N_PIC) {
        *y = (uint16_t)(VID_PIC_Y + (band - N_TOP) * 3);
        *h = 3;
    } else {
        *y = (uint16_t)(VID_PIC_Y + 288 + (band - N_TOP - N_PIC) * 2);
        *h = 2;
    }
}

static inline uint32_t line_addr(unsigned line) {
    return ((line & 0xC0) << 5) | ((line & 0x07) << 8) | ((line & 0x38) << 2);
}

const uint8_t *video_palette(uint8_t c) { return pal[c & 15]; }

void video_init(void) {
    for (int c = 0; c < 16; c++) {
        const uint8_t v = c >= 8 ? 0xFC : 0xD4;
        const uint8_t g = (c & 4) ? v : 0, r = (c & 2) ? v : 0, b = (c & 1) ? v : 0;
        pal[c][0] = b;
        pal[c][1] = g;
        pal[c][2] = r;
    }
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 16; b++)
            for (int k = 0; k < 3; k++)
                mix[a][b][k] = (uint8_t)(((pal[a][k] + pal[b][k]) >> 1) & 0xFC);
    for (int y = 0; y < VID_H; y++)
        row_border[y] = 7;
    video_invalidate();
}

void video_set_smooth(bool on) {
    if (smooth != on) {
        smooth = on;
        video_invalidate();
    }
}

bool video_smooth(void) { return smooth; }

void video_invalidate(void) {
    const uint32_t s = vport_irq_save();
    for (int i = 0; i < N_BANDS; i++)
        force[i] = true;
    vport_irq_restore(s);
}

void video_set_clip(uint16_t y_end) {
    if (y_end > VID_H)
        y_end = VID_H;
    const uint32_t s = vport_irq_save();
    const uint16_t old = clip_end;
    clip_end = y_end;
    if (y_end > old) {
        for (int i = 0; i < N_BANDS; i++) {
            uint16_t y, h;
            band_rows(i, &y, &h);
            if (y + h > old)
                force[i] = true;
        }
    }
    vport_irq_restore(s);
}

// ---------------------------------------------------------------------------
// Band rendering
// ---------------------------------------------------------------------------

static inline void fill_px(uint8_t *p, const uint8_t *c, unsigned n) {
    for (unsigned i = 0; i < n; i++, p += 3) {
        p[0] = c[0];
        p[1] = c[1];
        p[2] = c[2];
    }
}

static void render_line(uint8_t *row, const uint8_t *bm, const uint8_t *attr, bool flash) {
    uint8_t *p = row + VID_PIC_X * BYTES_PX;
    for (int x = 0; x < 32; x++) {
        const uint8_t a = attr[x];
        uint8_t ink = (a & 7) | ((a >> 3) & 8);
        uint8_t paper = ((a >> 3) & 7) | ((a >> 3) & 8);
        if ((a & 0x80) && flash) {
            const uint8_t t = ink;
            ink = paper;
            paper = t;
        }
        const uint8_t *ci = pal[ink], *cp = pal[paper];
        const uint8_t *cm = smooth ? mix[ink][paper] : 0;
        uint8_t b = bm[x];
        for (int pair = 0; pair < 4; pair++, b = (uint8_t)(b << 2)) {
            const uint8_t *c0 = (b & 0x80) ? ci : cp;
            const uint8_t *c2 = (b & 0x40) ? ci : cp;
            const uint8_t *c1 = (c0 == c2) ? c0 : (smooth ? cm : c0);
            p[0] = c0[0]; p[1] = c0[1]; p[2] = c0[2];
            p[3] = c1[0]; p[4] = c1[1]; p[5] = c1[2];
            p[6] = c2[0]; p[7] = c2[1]; p[8] = c2[2];
            p += 9;
        }
    }
}

static void blend_rows(uint8_t *dst, const uint8_t *a, const uint8_t *b) {
    // only the picture part; borders are filled separately
    const uint32_t *pa = (const uint32_t *)(a + VID_PIC_X * BYTES_PX);
    const uint32_t *pb = (const uint32_t *)(b + VID_PIC_X * BYTES_PX);
    uint32_t *pd = (uint32_t *)(dst + VID_PIC_X * BYTES_PX);
    for (int i = 0; i < 384 * BYTES_PX / 4; i++)
        pd[i] = ((((pa[i] >> 1) & 0x7E7E7E7Eu) + ((pb[i] >> 1) & 0x7E7E7E7Eu)) & 0xFCFCFCFCu);
}

static void render_borders(uint8_t *row, uint8_t colour, bool full) {
    const uint8_t *c = pal[colour & 7];
    if (full) {
        fill_px(row, c, VID_W);
    } else {
        fill_px(row, c, VID_PIC_X);
        fill_px(row + (VID_PIC_X + 384) * BYTES_PX, c, VID_W - VID_PIC_X - 384);
    }
}

// Compare a band with the shadow; if it differs (or is forced) render it into dst,
// update the shadow and return true.
static bool render_band(int band, uint8_t *dst) {
    uint16_t y, h;
    band_rows(band, &y, &h);
    if (y + h > clip_end)
        return false;

    if (band < N_TOP || band >= N_TOP + N_PIC) {
        bool dirty = force[band];
        for (int r = 0; r < h; r++)
            if (sh_border[y + r] != row_border[y + r])
                dirty = true;
        if (!dirty)
            return false;
        force[band] = false;
        for (int r = 0; r < h; r++) {
            const uint8_t bc = row_border[y + r];
            sh_border[y + r] = bc;
            render_borders(dst + r * ROW_BYTES, bc, true);
        }
        return true;
    }

    const int k = band - N_TOP;
    const unsigned l0 = (unsigned)k * 2, l1 = l0 + 1;
    const uint8_t *scr = zx_screen();
    const uint8_t *bm0 = scr + line_addr(l0), *bm1 = scr + line_addr(l1);
    const uint8_t *at = scr + 0x1800 + (l0 >> 3) * 32;
    bool has_flash = false;
    for (int x = 0; x < 32; x++)
        if (at[x] & 0x80)
            has_flash = true;
    const uint8_t fl = has_flash ? flash_phase : 0;

    bool dirty = force[band] || sh_flash[k] != fl;
    for (int r = 0; r < 3 && !dirty; r++)
        if (sh_border[y + r] != row_border[y + r])
            dirty = true;
    if (!dirty && (memcmp(sh_bitmap[l0], bm0, 32) || memcmp(sh_bitmap[l1], bm1, 32) || memcmp(sh_attr[k], at, 32)))
        dirty = true;
    if (!dirty)
        return false;

    force[band] = false;
    memcpy(sh_bitmap[l0], bm0, 32);
    memcpy(sh_bitmap[l1], bm1, 32);
    memcpy(sh_attr[k], at, 32);
    sh_flash[k] = fl;

    uint8_t *r0 = dst, *r1 = dst + ROW_BYTES, *r2 = dst + 2 * ROW_BYTES;
    render_line(r0, sh_bitmap[l0], sh_attr[k], fl);
    render_line(r2, sh_bitmap[l1], sh_attr[k], fl);
    if (smooth)
        blend_rows(r1, r0, r2);
    else
        memcpy(r1 + VID_PIC_X * BYTES_PX, r0 + VID_PIC_X * BYTES_PX, 384 * BYTES_PX);
    for (int r = 0; r < 3; r++) {
        const uint8_t bc = row_border[y + r];
        sh_border[y + r] = bc;
        render_borders(dst + r * ROW_BYTES, bc, false);
    }
    return true;
}

// Render the next band that needs it into buf[which]. Returns the band or -1.
static int render_next(uint8_t which) {
    for (;;) {
        while (cur_band < N_BANDS) {
            const int b = cur_band++;
            if (render_band(b, buf[which]))
                return b;
        }
        if (!rescan)
            return -1;
        rescan = false;
        cur_band = 0;
    }
}

static void send(int band, uint8_t which) {
    uint16_t y, h;
    band_rows(band, &y, &h);
    vport_window(0, y, VID_W, h);
    send_buf = which;
    running = true;
    vport_dma(buf[which], (uint32_t)h * ROW_BYTES);
}

// Pipeline step: send the band rendered ahead, render the one after it meanwhile.
static void pump(void) {
    if (stopping) {
        running = false;
        return;
    }
    int band = ready_band;
    uint8_t which = ready_buf;
    ready_band = -1;
    if (band < 0) {
        which = (uint8_t)(send_buf ^ 1);
        band = render_next(which);
        if (band < 0) {
            running = false;
            return;
        }
    }
    send(band, which);
    // render ahead into the other buffer while the DMA runs
    const uint8_t other = (uint8_t)(which ^ 1);
    const int next = render_next(other);
    if (next >= 0) {
        ready_band = next;
        ready_buf = other;
    }
}

void video_dma_done(void) {
    running = false;
    pump();
}

// ---------------------------------------------------------------------------
// Frame end
// ---------------------------------------------------------------------------

void video_frame_end(void) {
    // border colour per display row from this frame's log
    const zx_timing_t *tm = zx.tm;
    unsigned li = 0;
    uint8_t colour = zx.border_at_start;
    for (int y = 0; y < VID_H; y++) {
        // Spectrum line shown on this row (1.5x): may be negative (top border)
        const int line = (y < VID_PIC_Y) ? -((VID_PIC_Y - y) * 2 + 2) / 3
                       : (y - VID_PIC_Y) * 2 / 3;
        const int32_t t = (int32_t)tm->first_line + line * (int32_t)tm->line - 24;
        while (li < zx.border_n && (int32_t)zx.border_t[li] <= t)
            colour = zx.border_c[li++];
        row_border[y] = colour;
    }
    flash_phase = (zx.frame_count >> 4) & 1;

    const uint32_t s = vport_irq_save();
    stopping = false;
    rescan = true;
    if (!running)
        pump();
    vport_irq_restore(s);
}

void video_stop(void) {
    stopping = true;
    while (running) {
    }
    const uint32_t s = vport_irq_save();
    ready_band = -1;
    cur_band = N_BANDS;
    rescan = false;
    vport_irq_restore(s);
    // whatever was rendered ahead but not sent must be drawn again later
    video_invalidate();
}

bool video_idle(void) { return !running; }
