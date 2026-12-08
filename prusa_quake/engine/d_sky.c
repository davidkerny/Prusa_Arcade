/*
 Quake port to Silicon Labs EFR32MG24 and MGM240x
 by Nicola Wrachien (next-hack in the comments)

 Original Quake code has been deeply changed to run in only
 276 kB RAM, and 32 MB external flash, while maintaining all
 the game and 3D engine features (except music and multiplayer).

 Copyright (C) 1996-1997 Id Software, Inc.
 Copyright (C) 2023-2024 Nicola Wrachien (next-hack in the comments)
 on EFR32MG24 and MGM240 port.

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

 See the GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

 */
// d_sky.c
#include "quakedef.h"
#include "r_local.h"
#include "d_local.h"
#define SKY_SPAN_SHIFT	5
#define SKY_SPAN_MAX	(1 << SKY_SPAN_SHIFT)

/*
 =================
 D_Sky_uv_To_st
 =================
 */
void D_Sky_uv_To_st(int u, int v, fixed16_t *s, fixed16_t *t)
{
    float wu, wv, temp;
    vec3_t end;

    if (_g->r_refdef.vrect.width >= _g->r_refdef.vrect.height)
        temp = (float) _g->r_refdef.vrect.width;
    else
        temp = (float) _g->r_refdef.vrect.height;

    wu = 8192.0f * (float) (u - ((int) VID_WIDTH >> 1)) / temp;
    wv = 8192.0f * (float) (((int) VID_HEIGHT >> 1) - v) / temp;

    end[0] = 4096 * _g->vpn[0] + wu * _g->vright[0] + wv * _g->vup[0];
    end[1] = 4096 * _g->vpn[1] + wu * _g->vright[1] + wv * _g->vup[1];
    end[2] = 4096 * _g->vpn[2] + wu * _g->vright[2] + wv * _g->vup[2];
    end[2] *= 3;
    VectorNormalize(end);

    temp = skytime * skyspeed;	// TODO: add D_SetupFrame & set this there
    *s = (int) ((temp + 6 * (SKYSIZE / 2 - 1) * end[0]) * 0x10000);
    *t = (int) ((temp + 6 * (SKYSIZE / 2 - 1) * end[1]) * 0x10000);
}

/*
 =================
 D_DrawSkyScans8
 =================
 */
// prusa_quake: the sky is a fixed blue-grey gradient down the screen (palette 32-47),
// no texture, no animation.
void D_DrawSkyScans8(espan_t *pspan)
{
    do
    {
        int spanIndex = pspan - _g->basespan_p;
        int v = _g->basespanV_p[spanIndex];
        memset((byte*) _g->d_viewbuffer + screenwidth * v + pspan->u, 35 + v * 10 / DRAW_BUFFER_HEIGHT, pspan->count);
    } while ((pspan = getNextSpan(pspan, 1)) != NULL);
}

