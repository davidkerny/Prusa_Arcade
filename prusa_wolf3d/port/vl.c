// prusa_wolf3d: the video layer (engine/id_vl.h) for the printer's 480x320 display.
//
// One 8-bit frame buffer (150 KB, main SRAM). The game's 2D graphics are laid out for
// 320x200 and drawn scaled (x * 3/2, y * 8/5, nearest pixel); the 3D view (wl_draw.c)
// writes display pixels directly. Every drawing call marks the region it changed;
// VH_UpdateScreen sends just that region through the palette to the display
// (xb_present). A palette change marks the whole screen.
#include "wl_def.h"
#include "xb_port.h"

#define W XB_SCREENW
#define H XB_SCREENH

static byte framebuffer[W * H] __attribute__((aligned(4)));
static SDL_Surface fb_surface = { W, H, W, framebuffer };
SDL_Surface *screen = &fb_surface, *screenBuffer = &fb_surface;

int16_t  screenWidth = W, screenHeight = H;
unsigned screenPitch = W, bufferPitch = W;
boolean  screenfaded;
unsigned bordercolor;
uint32_t ylookup[H];

#define RGB(r, g, b) {(r)*255/63, (g)*255/63, (b)*255/63, SDL_ALPHA_OPAQUE}
const SDL_Color gamepal[] = {
#ifdef SPEAR
#include "sodpal.inc"
#else
#include "wolfpal.inc"
#endif
};
_Static_assert(sizeof(gamepal) / sizeof(gamepal[0]) == 256, "palette");

static SDL_Color curpal[256];
static uint32_t pal666[256];

// dirty region, display pixels: x0..x1-1, y0..y1-1 (empty when x0 >= x1)
static int dx0 = W, dy0 = H, dx1, dy1;

void VL_MarkDirty (int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    if (x < dx0) dx0 = x;
    if (y < dy0) dy0 = y;
    if (x + w > dx1) dx1 = x + w;
    if (y + h > dy1) dy1 = y + h;
}

static void palette_changed (void)
{
    for (int i = 0; i < 256; i++)
        pal666[i] = curpal[i].b | (curpal[i].g << 8) | ((uint32_t)curpal[i].r << 16); // bytes B, G, R: the panel's order (lcd.c)
    VL_MarkDirty(0, 0, W, H);
}

boolean xb_frame_in_level; // wl_draw.c: this update is a frame of the 3D view
extern int damagecount;    // wl_play.c

void VH_UpdateScreen (SDL_Surface *surface)
{
    (void)surface;
    if (dx0 < dx1 && dy0 < dy1)
        xb_present(framebuffer, pal666, dx0, dy0, dx1 - dx0, dy1 - dy0);
    dx0 = W; dy0 = H; dx1 = dy1 = 0;
    // The status LEDs: red when hit, the middle one yellow for 0.1 s after a shot; off
    // outside a level.
    xb_frame_done(xb_frame_in_level, xb_frame_in_level ? damagecount : 0,
                  xb_frame_in_level && xb_ticks_ms() - xb_last_shot_ms < 100);
    xb_frame_in_level = false;
}

// The 3D view's per-column tables (id_vl.c allocated them here), at the screen's width.
static short   pixelangle_buf[W];
static int16_t wallheight_buf[W];

void VL_SetVGAPlaneMode (void)
{
    pixelangle = pixelangle_buf;
    wallheight = wallheight_buf;
    for (int i = 0; i < H; i++)
        ylookup[i] = i * W;
    memcpy(curpal, gamepal, sizeof(curpal));
    palette_changed();
    memset(framebuffer, 0, sizeof(framebuffer));
}

void VL_Shutdown (void) {}

void VL_ClearScreen (int color)
{
    memset(framebuffer, color, sizeof(framebuffer));
    VL_MarkDirty(0, 0, W, H);
}

/*
=============================================================================

                        PALETTE OPS

=============================================================================
*/

void VL_ConvertPalette (const byte *srcpal, SDL_Color *destpal, int numColors)
{
    for (int i = 0; i < numColors; i++)
    {
        destpal[i].r = *srcpal++ * 255 / 63;
        destpal[i].g = *srcpal++ * 255 / 63;
        destpal[i].b = *srcpal++ * 255 / 63;
        destpal[i].a = SDL_ALPHA_OPAQUE;
    }
}

void VL_FillPalette (int red, int green, int blue)
{
    for (int i = 0; i < 256; i++)
    {
        curpal[i].r = red;
        curpal[i].g = green;
        curpal[i].b = blue;
        curpal[i].a = SDL_ALPHA_OPAQUE;
    }
    palette_changed();
}

void VL_SetPalette (const SDL_Color *palette, bool forceupdate)
{
    memcpy(curpal, palette, sizeof(curpal));
    palette_changed();
    if (forceupdate)
        VH_UpdateScreen(screenBuffer);
}

void VL_SetShiftedPalette (const SDL_Color *base, int r, int g, int b, int num, int den)
{
    for (int i = 0; i < 256; i++)
    {
        curpal[i].r = base[i].r + (r - base[i].r) * num / den;
        curpal[i].g = base[i].g + (g - base[i].g) * num / den;
        curpal[i].b = base[i].b + (b - base[i].b) * num / den;
        curpal[i].a = SDL_ALPHA_OPAQUE;
    }
    palette_changed();
}

void VL_GetPalette (SDL_Color *palette)
{
    memcpy(palette, curpal, sizeof(curpal));
}

// Each step of a fade sends the whole screen (about 90 ms on the printer), so fades get
// at most XB_FADE_STEPS steps instead of Wolf's 30 at 70 Hz.
#ifndef XB_FADE_STEPS
#define XB_FADE_STEPS 5
#endif

static SDL_Color from[256]; // the palette a fade starts from (one fade at a time)

void VL_FadeOut (int start, int end, int red, int green, int blue, int steps)
{
    red = red * 255 / 63;
    green = green * 255 / 63;
    blue = blue * 255 / 63;
    if (steps > XB_FADE_STEPS) steps = XB_FADE_STEPS;
    memcpy(from, curpal, sizeof(from));
    for (int i = 1; i < steps; i++)
    {
        for (int j = start; j <= end; j++)
        {
            curpal[j].r = from[j].r + (red - from[j].r) * i / steps;
            curpal[j].g = from[j].g + (green - from[j].g) * i / steps;
            curpal[j].b = from[j].b + (blue - from[j].b) * i / steps;
        }
        palette_changed();
        VH_UpdateScreen(screenBuffer);
    }
    VL_FillPalette(red, green, blue);
    VH_UpdateScreen(screenBuffer);
    screenfaded = true;
}

void VL_FadeIn (int start, int end, const SDL_Color *palette, int steps)
{
    if (steps > XB_FADE_STEPS) steps = XB_FADE_STEPS;
    memcpy(from, curpal, sizeof(from));
    for (int i = 1; i < steps; i++)
    {
        for (int j = start; j <= end; j++)
        {
            curpal[j].r = from[j].r + (palette[j].r - from[j].r) * i / steps;
            curpal[j].g = from[j].g + (palette[j].g - from[j].g) * i / steps;
            curpal[j].b = from[j].b + (palette[j].b - from[j].b) * i / steps;
        }
        palette_changed();
        VH_UpdateScreen(screenBuffer);
    }
    VL_SetPalette(palette, true);
    screenfaded = false;
}

/*
=============================================================================

                            PIXEL OPS

=============================================================================
*/

byte *VL_LockSurface (SDL_Surface *surface)
{
    return surface->pixels;
}

void VL_UnlockSurface (SDL_Surface *surface)
{
    (void)surface;
}

byte VL_GetPixel (int x, int y)
{
    return framebuffer[XB_SY(y) * W + XB_SX(x)];
}

void VL_BarScaledCoord (int scx, int scy, int scwidth, int scheight, int color)
{
    if (scx < 0) { scwidth += scx; scx = 0; }
    if (scy < 0) { scheight += scy; scy = 0; }
    if (scx + scwidth > W) scwidth = W - scx;
    if (scy + scheight > H) scheight = H - scy;
    if (scwidth <= 0 || scheight <= 0) return;
    byte *dest = framebuffer + scy * W + scx;
    for (int y = 0; y < scheight; y++, dest += W)
        memset(dest, color, scwidth);
    VL_MarkDirty(scx, scy, scwidth, scheight);
}

// 320x200 rectangle -> display rectangle (neighbouring rectangles meet without gaps)
void VL_Bar (int x, int y, int width, int height, int color)
{
    VL_BarScaledCoord(XB_SX(x), XB_SY(y), XB_SX(x + width) - XB_SX(x), XB_SY(y + height) - XB_SY(y), color);
}

void VL_Plot (int x, int y, int color)
{
    VL_Bar(x, y, 1, 1, color);
}

void VL_Hlin (int x, int y, int width, int color)
{
    VL_Bar(x, y, width, 1, color);
}

void VL_Vlin (int x, int y, int height, int color)
{
    VL_Bar(x, y, 1, height, color);
}

// A width x height picture (one byte per pixel, rows) at 320x200 position x, y, scaled:
// every display pixel takes the picture pixel it lies in.
void VL_MemToScreen (const byte *source, int width, int height, int x, int y)
{
    const int x0 = XB_SX(x), x1 = XB_SX(x + width);
    const int y0 = XB_SY(y), y1 = XB_SY(y + height);
    for (int sy = y0; sy < y1 && sy < H; sy++)
    {
        if (sy < 0) continue;
        const int row = (sy * 5 + 4) / 8 - y; // the 200-line row this display row shows
        const byte *src = source + row * width;
        byte *dest = framebuffer + sy * W;
        for (int sx = x0; sx < x1 && sx < W; sx++)
            if (sx >= 0)
                dest[sx] = src[(sx * 2 + 1) / 3 - x];
    }
    VL_MarkDirty(x0, y0, x1 - x0, y1 - y0);
}

// One 320x200 pixel as the 1x1 to 2x2 block of display pixels it covers (the callers
// mark the region).
void XB_PutScaledPixel (int x, int y, int color)
{
    const int x0 = XB_SX(x), x1 = XB_SX(x + 1);
    const int y0 = XB_SY(y), y1 = XB_SY(y + 1);
    if (x < 0 || y < 0 || x1 > W || y1 > H) return;
    byte *dest = framebuffer + y0 * W;
    for (int sy = y0; sy < y1; sy++, dest += W)
        for (int sx = x0; sx < x1; sx++)
            dest[sx] = (byte)color;
}

/*
=============================================================================

                            FIZZLE FADE

=============================================================================
*/

// The original sets random single pixels on a VGA screen. Over the SPI only whole lines
// make sense: the lines of the region go out in a random order (a 9-bit LFSR), paced over
// the given time.
boolean VL_FizzleRegion (int x, int y, int w, int h, unsigned frames, boolean abortable)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return false;
    const uint32_t start = xb_ticks_ms();
    const uint32_t total_ms = frames * 1000 / 70;
    unsigned lfsr = 1, sent = 0;
    // Every value 1..511 once; lines 2*(v-1) and 2*(v-1)+1 cover 0..1021.
    do
    {
        const unsigned bit = ((lfsr >> 0) ^ (lfsr >> 4)) & 1;
        lfsr = (lfsr >> 1) | (bit << 8);
        const int line = 2 * (int)(lfsr - 1);
        if (line < h)
        {
            xb_present(framebuffer, pal666, x, y + line, w, (line + 1 < h) ? 2 : 1);
            sent += 2;
            const uint32_t due = total_ms * sent / (unsigned)h;
            while (xb_ticks_ms() - start < due)
            {
                if (abortable)
                {
                    IN_ProcessEvents();
                    if (LastScan)
                    {
                        VL_MarkDirty(x, y, w, h);
                        VH_UpdateScreen(screenBuffer);
                        return true;
                    }
                }
                xb_delay_ms(1);
            }
        }
    }
    while (lfsr != 1);
    return false;
}
