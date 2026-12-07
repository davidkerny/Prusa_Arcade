// prusa_wolf3d: drawing of the game's 2D graphics (engine/id_vh.h), scaled from 320x200 to
// the 480x320 display (port/vl.c).
//
// Pictures stay Huffman compressed in flash, as in VGAGRAPH: VWB_DrawPic decodes one
// while drawing it, every decoded pixel straight into its place in the frame buffer
// (pictures are stored in the VGA's four planes: all pixels 0, 4, 8 ... of every row,
// then 1, 5, 9 ...). No picture is ever held in RAM.
#include "wl_def.h"
#include "xb_port.h"

const pictabletype *pictable;

int     px, py;
byte    fontcolor, backcolor;
int     fontnumber;

void XB_PutScaledPixel (int x, int y, int color);
extern const huffnode *xb_grhuffman; // port/ca.c

//==========================================================================

void VWB_DrawPropString (const char *string)
{
    const fontstruct *font = (const fontstruct *) grsegs[STARTFONT + fontnumber];
    const int height = font->height;
    const int startx = px;
    byte ch;

    while ((ch = (byte)*string++) != 0)
    {
        int width = font->width[ch];
        const byte *source = ((const byte *)font) + font->location[ch];
        while (width--)
        {
            for (int i = 0; i < height; i++)
                if (source[i * font->width[ch]])
                    XB_PutScaledPixel(px, py + i, fontcolor);
            source++;
            px++;
        }
    }
    VL_MarkDirty(XB_SX(startx), XB_SY(py), XB_SX(px) - XB_SX(startx), XB_SY(py + height) - XB_SY(py));
}

static void VWL_MeasureString (const char *string, word *width, word *height, const fontstruct *font)
{
    *height = font->height;
    for (*width = 0; *string; string++)
        *width += font->width[*((const byte *)string)];   // proportional width
}

void VW_MeasurePropString (const char *string, word *width, word *height)
{
    VWL_MeasureString(string, width, height, (const fontstruct *)grsegs[STARTFONT + fontnumber]);
}

void VWB_DrawTile8 (int x, int y, int tile)
{
    VL_MemToScreen(grsegs[STARTTILE8] + tile * 64, 8, 8, x, y);
}

// Decode picture 'chunknum' and draw it at 320x200 position x, y.
void VWB_DrawPic (int x, int y, int chunknum)
{
    const int picnum = chunknum - STARTPICS;
    const int width = pictable[picnum].width, height = pictable[picnum].height;
    const byte *src = grsegs[chunknum];
    if (!src || width <= 0 || height <= 0)
        return;

    x &= ~7;
    const uint32_t expanded = ReadLong((void *)src);
    src += 4;

    const huffnode *head = xb_grhuffman + 254; // the head node is always node 254
    const huffnode *node = head;
    const int pwidth = width >> 2;
    int plane = 0, row = 0, col = 0; // where the next decoded byte goes
    uint32_t written = 0;
    byte val = *src++, mask = 1;

    while (written < expanded)
    {
        const word nodeval = (val & mask) ? node->bit1 : node->bit0;
        if (mask == 0x80)
        {
            val = *src++;
            mask = 1;
        }
        else
            mask <<= 1;

        if (nodeval < 256)
        {
            XB_PutScaledPixel(x + col * 4 + plane, y + row, nodeval);
            written++;
            node = head;
            if (++col == pwidth)
            {
                col = 0;
                if (++row == height)
                {
                    row = 0;
                    plane++;
                }
            }
        }
        else
            node = xb_grhuffman + (nodeval - 256);
    }
    VL_MarkDirty(XB_SX(x), XB_SY(y), XB_SX(x + width) - XB_SX(x), XB_SY(y + height) - XB_SY(y));
}

void VWB_Bar (int x, int y, int width, int height, int color)
{
    VW_Bar(x, y, width, height, color);
}

void VWB_Plot (int x, int y, int color)
{
    VW_Bar(x, y, 1, 1, color);
}

void VWB_Hlin (int x1, int x2, int y, int color)
{
    VW_Bar(x1, y, x2 - x1 + 1, 1, color);
}

void VWB_Vlin (int y1, int y2, int x, int color)
{
    VW_Bar(x, y1, 1, y2 - y1 + 1, color);
}

/*
=============================================================================

                        WOLFENSTEIN STUFF

=============================================================================
*/

void VH_Startup (void)
{
    pictable = (const pictabletype *) grsegs[STRUCTPIC];
}

// The new picture is in the frame buffer already: show the region (display pixels) in a
// random order of lines (port/vl.c).
boolean FizzleFade (SDL_Surface *source, int x1, int y1,
    unsigned width, unsigned height, unsigned frames, boolean abortable)
{
    (void)source;
    IN_StartAck();
    return VL_FizzleRegion(x1, y1, width, height, frames, abortable);
}
