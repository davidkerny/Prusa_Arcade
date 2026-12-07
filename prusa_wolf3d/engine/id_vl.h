// ID_VL.H
//
// prusa_wolf3d: rewritten for the printer's display (port/vl.c). One 8-bit frame buffer of
// 480x320 pixels in RAM; VH_UpdateScreen sends the part that changed to the ILI9488.
// The 2D graphics of the game (pictures, fonts, menus, the status bar) are laid out for
// 320x200: they are drawn scaled to 480x320 (x * 3/2, y * 8/5). The 3D view is drawn
// at the display's own resolution.

#ifndef __ID_VL_H_
#define __ID_VL_H_

// wolf compatability

//===========================================================================

#define CHARWIDTH		2
#define TILEWIDTH		4

#define XB_SCREENW      480
#define XB_SCREENH      320
// 320x200 coordinates -> display pixels (the left / top edge of a 320x200 pixel)
#define XB_SX(x)        (((x) * 3) >> 1)
#define XB_SY(y)        (((y) * 8) / 5)
// the display row where the status bar starts (its 40 lines are y 160..199)
#define XB_STATUSTOP    XB_SY(200 - STATUSLINES)

//===========================================================================

extern SDL_Surface *screen, *screenBuffer;

extern  int16_t  screenWidth, screenHeight;
extern  unsigned screenPitch, bufferPitch;

extern	boolean  screenfaded;
extern	unsigned bordercolor;

extern  uint32_t ylookup[XB_SCREENH];

extern const SDL_Color gamepal[256];

//===========================================================================

//
// VGA hardware routines
//

#define VL_WaitVBL(a)        SDL_Delay((a)*8)
void VL_ClearScreen (int color);

void VL_SetVGAPlaneMode (void);
void VL_Shutdown (void);

void VL_ConvertPalette(const byte *srcpal, SDL_Color *destpal, int numColors);
void VL_FillPalette (int red, int green, int blue);
void VL_SetPalette  (const SDL_Color *palette, bool forceupdate);
// prusa_wolf3d: the palette moved fraction num/den of the way to (r, g, b), 0..255 each,
// without a table in RAM (the red and white flashes of wl_play.c)
void VL_SetShiftedPalette (const SDL_Color *base, int r, int g, int b, int num, int den);
void VL_GetPalette  (SDL_Color *palette);
void VL_FadeOut     (int start, int end, int red, int green, int blue, int steps);
void VL_FadeIn      (int start, int end, const SDL_Color *palette, int steps);

byte *VL_LockSurface(SDL_Surface *surface);
void VL_UnlockSurface(SDL_Surface *surface);

byte VL_GetPixel        (int x, int y);
void VL_Plot            (int x, int y, int color);
void VL_Hlin            (int x, int y, int width, int color);
void VL_Vlin            (int x, int y, int height, int color);
void VL_BarScaledCoord  (int scx, int scy, int scwidth, int scheight, int color);
void VL_Bar             (int x, int y, int width, int height, int color);

void VL_MemToScreen (const byte *source, int width, int height, int x, int y);

// prusa_wolf3d: the region (display pixels) that changed since the last update
void VL_MarkDirty (int scx, int scy, int scwidth, int scheight);
// prusa_wolf3d: reveal the region on the display line by line in a random order over
// 'frames' 70 Hz tics (the fizzle fade); true if a key aborted it
boolean VL_FizzleRegion (int scx, int scy, int scwidth, int scheight, unsigned frames, boolean abortable);

#endif
