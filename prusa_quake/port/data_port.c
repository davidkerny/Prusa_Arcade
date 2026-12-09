/*
 prusa_quake: what of the pak is copied to flash, and when (policy over port/pcache.c).

 - boot (common zone, sectors 12-16, rebuilt at every start): the pak directory,
   gfx/palette.lmp, gfx.wad's directory and status bar pictures (see tools/pakprep.py);
 - other gfx.wad lumps read while playing: into the level zone when first read (other
   pictures are read from the stick: menus, loading screens);
 - a map (maps/<name>.bsp, not b_*): its texture and lightmap lumps, when it is opened;
   the rest of the BSP is read from the stick while loading: the engine keeps its own copy;
 - small brush models (maps/b_*.bsp) and sprites (*.spr): whole, when opened;
 - alias models (*.mdl): at level start (port_models_preload; the player and weapon models
   when first drawn), all but MG24Quake's per-triangle copy of the skins; the original skins
   are then drawn straight from flash. Too little room: frames of the biggest models stay on
   the stick (read for every draw).
 Anything else (menu pictures, the BSP while it loads) is read from the stick as needed.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "quakedef.h"
#include "plat.h"
#ifdef QUAKE_XFLASH
#include "xcache.h"
// textureCacheBuffer while a level loads: model table (port_models_preload), the xFLASH
// file's range list, the littlefs state
#define XLIST (10 * 1024)
#define XSCRATCH (20 * 1024 - XCACHE_SCRATCH)
extern uint8_t textureCacheBuffer[];
static uint32_t ext_size;
static uint32_t x_lumps[4];       // lighting off/len, textures off/len of the current level
static uint32_t x_level = 0xFFFFFFFFu;
extern short mod_numknown;
#endif


static uint32_t wad_off, wad_len;   // gfx.wad
static uint32_t map_lumps[4];         // lighting off/len, textures off/len of the current map
enum { M_UNTRIED, M_FULL, M_STREAM, M_STICK };
static uint8_t model_state[MAX_MOD_KNOWN];   // per level

void port_data_init(uint32_t pak_size)
{
    ext_lo = (uint8_t *) EXT_BASE;
    ext_hi = ext_lo + pak_size;
    pcache_init(pak_size, XB_VERSION);
#ifdef QUAKE_XFLASH
    ext_size = pak_size;
    xcache_init(textureCacheBuffer + XSCRATCH);   // checks only, never writes
#endif
}

// Into flash if it fits; else it stays on the stick (read on demand: slower, never fatal).
static void resident_or_die(uint32_t off, uint32_t len, int common, const char *what)
{
    if (pcache_make_resident(off, len, common))
    {
        pcache_stats.not_resident++;
        Con_Printf("%s stays on the stick (%u KB, %d KB free)\n", what, len / 1024, pcache_level_free() / 1024);
    }
}

byte *port_pak_file(const char *name, unsigned *size)
{
    uint32_t len;
    uint32_t off = pcache_find_file(name, &len);
    if (off == 0xFFFFFFFFu)
        return NULL;
    *size = len;
    if (!strcmp(name, "gfx/palette.lmp"))
        resident_or_die(off, len, 1, name);
    else if (!strcmp(name, "gfx.wad"))
    {
        wad_off = off;
        wad_len = len;
        int32_t h[3];   // "WAD2", numlumps, infotableofs: header and directory in the common zone
        pcache_read(off, h, sizeof h);
        resident_or_die(off + h[2], h[1] * 32, 1, "wad directory");
        // status bar pictures: tools/pakprep.py puts them first, CONCHARS after them. One
        // range (with the header) in the common zone; never read from the stick while playing.
        uint32_t hud = len;
        for (int i = 0; i < h[1]; i++)
        {
            const uint8_t *e = pcache_flash_ptr(off + h[2] + i * 32, 32);
            if (e && !strncmp((const char *) e + 16, "CONCHARS", 16))
                memcpy(&hud, e, 4);
        }
        if (hud > 128 * 1024 || pcache_make_resident(off, hud, 1))
            resident_or_die(off, 12, 1, "wad header");   // unprepared pak: lumps when first read
    }
    else if (!strncmp(name, "maps/b_", 7) || strstr(name, ".spr"))
        resident_or_die(off, len, 0, name);
    else if (!strncmp(name, "maps/", 5) && strstr(name, ".bsp"))
    {
        // copied after the engine has stored its level data (port_models_preload): the engine's
        // part cannot stay on the stick, these can
        int32_t lumps[2 * HEADER_LUMPS];
        pcache_read(off + 4, lumps, sizeof lumps);
        map_lumps[0] = off + lumps[2 * LUMP_LIGHTING];
        map_lumps[1] = lumps[2 * LUMP_LIGHTING + 1];
        map_lumps[2] = off + lumps[2 * LUMP_TEXTURES];
        map_lumps[3] = lumps[2 * LUMP_TEXTURES + 1];
    }
    return (byte *) (EXT_BASE + off);
}

void port_level_reset(const char *mapname)
{
    Con_DPrintf("level %s\n", mapname);
    memset(model_state, 0, sizeof model_state);
    pcache_level_reset();
}

// --- alias models ---------------------------------------------------------------------------
// The model file in the pak minus MG24Quake's per-triangle copies of the skins goes to flash.
// If that does not fit, the animation frames (the bulk) stay on the stick: read for every
// draw (slower, counted as misses), the rest (skins, triangles) still in flash.

typedef struct { uint32_t base, end, fmin, fmax, size, fsize, tmin, tmax, skins; } mspan_t;

static void model_span(aliashdr_t *ph, mspan_t *s)
{
    mdl_t *pmdl = (mdl_t *) ((byte *) ph + ph->model);
    maliasskindesc_t *sd = (maliasskindesc_t *) ((byte *) ph + ph->skindesc);
    uint32_t fstart, flen, fsz = pmdl->numverts * sizeof(trivertx_t);
    s->base = (uint32_t) ph->extMemAddress - EXT_BASE;
    if (pcache_file_of(s->base, &fstart, &flen))
        Sys_Error("model not in pak");
    s->end = fstart + flen;
    s->fmin = 0xFFFFFFFFu;
    s->fmax = 0;
    for (int i = 0; i < pmdl->numframes; i++)
    {
        uint32_t o;
        if (ph->frames[i].type == ALIAS_SINGLE)
        {
            o = s->base + ph->frames[i].frame;
            s->fmin = o < s->fmin ? o : s->fmin;
            s->fmax = o + fsz > s->fmax ? o + fsz : s->fmax;
        }
        else
        {
            maliasgroup_t *g = (maliasgroup_t *) ((byte *) ph + ph->frames[i].frame);
            for (int k = 0; k < g->numframes; k++)
            {
                o = s->base + g->frames[k].frame;
                s->fmin = o < s->fmin ? o : s->fmin;
                s->fmax = o + fsz > s->fmax ? o + fsz : s->fmax;
            }
        }
    }
    // MG24Quake's per-triangle skin offsets ("mtod"): only used when the skin is not in
    // internal flash; it always is here (model_load), so they stay out too.
    s->tmin = 0xFFFFFFFFu;
    s->tmax = 0;
    for (int i = 0; i < pmdl->numtris; i++)
    {
        mtriangle_t t;
        pcache_read(s->base + ph->triangles + i * sizeof t, &t, sizeof t);
        const uint32_t lo = s->base + (t.triangleOffsetDataPos << 2);
        const uint32_t hi = lo + ((sizeof(mtriangleOffsetData_t) + sizeof(uint16_t) * t.triangleOffsetNumber + 3) & ~3u);
        s->tmin = lo < s->tmin ? lo : s->tmin;
        s->tmax = hi > s->tmax ? hi : s->tmax;
    }
    if (s->tmax <= s->tmin)
        s->tmin = s->tmax = 0;
    s->size = s->end - s->base - (s->tmax - s->tmin);
    s->skins = 0;
    for (int k = 0; k < pmdl->numskins; k++)
    {
        s->size -= sd[k].originalSkin - sd[k].skin;
        s->skins += pmdl->skinwidth * pmdl->skinheight;
    }
    s->fsize = s->fmax > s->fmin ? s->fmax - s->fmin : 0;
}

// Make [base, end) resident, minus the per-triangle skins, minus [cut_lo, cut_hi).
static int model_resident(aliashdr_t *ph, const mspan_t *s, uint32_t cut_lo, uint32_t cut_hi)
{
    mdl_t *pmdl = (mdl_t *) ((byte *) ph + ph->model);
    maliasskindesc_t *sd = (maliasskindesc_t *) ((byte *) ph + ph->skindesc);
    uint32_t pos = s->base;
    while (pos < s->end)
    {
        uint32_t cut = s->end, resume = s->end;
        for (int k = 0; k <= pmdl->numskins + 1; k++)   // next hole at or after pos
        {
            uint32_t lo = k < pmdl->numskins ? s->base + sd[k].skin : k == pmdl->numskins ? cut_lo : s->tmin;
            uint32_t hi = k < pmdl->numskins ? s->base + sd[k].originalSkin : k == pmdl->numskins ? cut_hi : s->tmax;
            if (lo < hi && hi > pos && lo < cut)
            {
                cut = lo > pos ? lo : pos;
                resume = hi;
            }
        }
        if (cut > pos && pcache_make_resident(pos, cut - pos, 0))
            return -1;
        pos = resume;
    }
    return 0;
}

static int model_load(model_t *m, aliashdr_t *ph, int stream)
{
    mspan_t s;
    model_span(ph, &s);
    uint32_t before = pcache_stats.resident_bytes;
    if (model_resident(ph, &s, stream ? s.fmin : 0, stream ? s.fmax : 0))
        return -1;   // what did fit stays resident (no harm)
    mdl_t *pmdl = (mdl_t *) ((byte *) ph + ph->model);
    maliasskindesc_t *sd = (maliasskindesc_t *) ((byte *) ph + ph->skindesc);
    for (int k = 0; k < pmdl->numskins; k++)
    {
        const uint8_t *p = pcache_flash_ptr(s.base + sd[k].originalSkin, pmdl->skinwidth * pmdl->skinheight);
        if (p && (uint32_t) sd[k].pCachedSkin == 0xFFFFFFFFu)
            pcache_engine_write((uint8_t *) &sd[k].pCachedSkin, &p, sizeof p);
    }
    pcache_stats.model_bytes += pcache_stats.resident_bytes - before;
    if (stream)
        pcache_stats.models_streamed++;
    else
        pcache_stats.models_loaded++;
#ifdef XB_HOST
    printf("model %s %u%s\n", getStringFromIndex(m->nameIdx), pcache_stats.resident_bytes - before, stream ? " frames on the stick" : "");
#endif
    return 0;
}

// Called before an alias model is drawn: load it when it was not (player, weapon models).
int port_model_ready(struct model_s *m, void *hdr)
{
    int idx = m - mod_known;
    if (model_state[idx] != M_UNTRIED)
        return 0;
    model_state[idx] = !model_load(m, hdr, 0) ? M_FULL : !model_load(m, hdr, 1) ? M_STREAM : M_STICK;
    if (model_state[idx] == M_STICK)
    {
        pcache_stats.models_skipped++;
        Con_Printf("%s read from the stick\n", getStringFromIndex(m->nameIdx));
    }
    return 0;   // always drawn (what is not in flash comes from the stick)
}

// Level start, after the engine stored its level data. Order (what does not fit stays on the
// stick, read on demand): 1. every alias model but the player (never drawn in single
// player) without its frames: skins, triangles (small, used for every draw); 2. map
// lightmaps; 3. map textures; 4. model frames, smallest first.
#define WAD_RESERVE (8 * 1024)   // status bar pictures are in the common zone; this is for other lumps
static int keep_reserve(uint32_t off, uint32_t len)   // level zone, WAD_RESERVE kept free
{
    if (pcache_level_free() < (int) (len + PCACHE_ENGINE_FLOOR + WAD_RESERVE))
        return -1;
    return pcache_make_resident(off, len, 0);
}

// Order into flash: lightmaps and textures first (PC test: with them on the stick, the
// surface cache reads them ~20x more often than models' frames), then the frames: weapons in
// the hand (drawn every frame) first, then the smaller models first.
static uint32_t model_rank(model_t *m, uint32_t fsize)
{
    return strncmp(getStringFromIndex(m->nameIdx), "progs/v_", 8) ? fsize : 0;
}

void port_models_preload(model_t **list, int n)
{
    // scratch: the surface-rendering buffer (rebuilt every frame; nothing is drawn while loading)
    extern uint8_t textureCacheBuffer[];
    mspan_t *span = (mspan_t *) textureCacheBuffer;
    uint8_t *pick = (uint8_t *) (span + MAX_MOD_KNOWN);
    pcache_stats.need_light = map_lumps[1];
    pcache_stats.need_tex = map_lumps[3];
    const uint32_t lumps[4] = {map_lumps[0], map_lumps[1], map_lumps[2], map_lumps[3]};
    (void) lumps;
    pcache_stats.need_models = pcache_stats.need_frames = pcache_stats.need_skins = 0;
    for (int i = 1; i < n; i++)
    {
        model_t *m = list[i];
        pick[i] = m && m->type == mod_alias && strcmp(getStringFromIndex(m->nameIdx), "progs/player.mdl");
        if (pick[i])
        {
            void *ph = Mod_Extradata(m);
            model_span(ph, &span[i]);
            pcache_stats.need_models += span[i].size;
            pcache_stats.need_frames += span[i].fsize;
            pcache_stats.need_skins += span[i].skins;
#ifdef XB_HOST
            {
                aliashdr_t *a = ph;
                mdl_t *pm = (mdl_t *) ((byte *) a + a->model);
                maliasskindesc_t *sk = (maliasskindesc_t *) ((byte *) a + a->skindesc);
                printf("need %s %u frames %u [%x..%x) file %x..%x skin0 %x..%x orig %x (%dx%d x%d) stverts %x tris %x ntris %d nverts %d\n",
                       getStringFromIndex(m->nameIdx), span[i].size, span[i].fsize, span[i].fmin - span[i].base,
                       span[i].fmax - span[i].base, 0, span[i].end - span[i].base, sk[0].skin, sk[0].originalSkin,
                       sk[0].originalSkin, pm->skinwidth, pm->skinheight, pm->numskins, a->stverts, a->triangles,
                       pm->numtris, pm->numverts);
            }
#endif
            model_state[m - mod_known] = !model_load(m, ph, 1) ? M_STREAM : M_STICK;
            if (model_state[m - mod_known] == M_STICK)
                pcache_stats.models_skipped++;
        }
    }
    // lightmaps, textures: whole if they fit (one range each), else lightmaps in 8 KB pieces and
    // textures one by one, as much as fits
    if (map_lumps[1] && !keep_reserve(map_lumps[0], map_lumps[1]))
        map_lumps[1] = 0;
    if (map_lumps[3] && !keep_reserve(map_lumps[2], map_lumps[3]))
        map_lumps[3] = 0;
#ifdef QUAKE_XFLASH
    if (xcache.on)   // what did not fit whole goes to the xFLASH file in one piece (few ranges)
        map_lumps[1] = map_lumps[3] = 0;
#endif
    for (uint32_t o = 0; o < map_lumps[1]; o += 8192)
        if (keep_reserve(map_lumps[0] + o, map_lumps[1] - o < 8192 ? map_lumps[1] - o : 8192))
            pcache_stats.not_resident++;
    if (map_lumps[3])
    {
        int32_t nt;
        pcache_read(map_lumps[2], &nt, 4);
        for (int i = 0; i < nt; i++)
        {
            int32_t a, b = map_lumps[3];
            pcache_read(map_lumps[2] + 4 + 4 * i, &a, 4);
            if (a < 0)
                continue;
            for (int k = 0; k < nt; k++)   // the next texture's start (or the lump end)
            {
                int32_t c;
                pcache_read(map_lumps[2] + 4 + 4 * k, &c, 4);
                if (c > a && c < b)
                    b = c;
            }
            if (keep_reserve(map_lumps[2] + a, b - a))
                pcache_stats.not_resident++;
        }
    }
    for (;;)
    {
        int best = 0;
        for (int i = 1; i < n; i++)
            if (pick[i] && model_state[list[i] - mod_known] == M_STREAM && span[i].fsize &&
                (!best || model_rank(list[i], span[i].fsize) < model_rank(list[best], span[best].fsize)))
                best = i;
        // keep WAD_RESERVE for status bar pictures (port_data_miss)
        if (!best || pcache_level_free() < (int) (span[best].fsize + PCACHE_ENGINE_FLOOR + WAD_RESERVE) ||
            pcache_make_resident(span[best].fmin, span[best].fsize, 0))
            break;
        model_state[list[best] - mod_known] = M_FULL;
        pcache_stats.models_loaded++;
        pcache_stats.models_streamed--;
        pcache_stats.model_bytes += span[best].fsize;
    }
    memset(map_lumps, 0, sizeof map_lumps);
#ifdef QUAKE_XFLASH
    memcpy(x_lumps, lumps, sizeof x_lumps);   // the xFLASH file is made when the level runs
#endif
}

int port_data_miss(uint32_t off, uint32_t len)
{
    static int busy;
    static uint8_t failed[64];   // per level: wad lumps that did not fit (bit per lump)
    static uint32_t failed_level = 0xFFFFFFFFu;
    if (busy || off < wad_off || off + len > wad_off + wad_len)
        return -1;
    if (failed_level != pcache_stats.levels)
    {
        memset(failed, 0, sizeof failed);
        failed_level = pcache_stats.levels;
    }
    busy = 1;   // the reads below are misses too
    int r = -1;
    int32_t h[3];   // "WAD2", numlumps, infotableofs
    pcache_read(wad_off, h, sizeof h);
    for (int i = 0; i < h[1]; i++)
    {
        int32_t l[2];   // filepos, disksize
        pcache_read(wad_off + h[2] + i * 32, l, sizeof l);
        uint32_t lo = wad_off + l[0];
        if (off >= lo && off + len <= lo + l[1])
        {
            if (i < 512 && (failed[i / 8] & (1 << (i & 7))))
                break;
            r = pcache_make_resident(lo, l[1], 2);
            if (r && i < 512)
                failed[i / 8] |= 1 << (i & 7);
#ifdef XB_HOST
            static int n;
            if (r && n++ < 5)
                printf("wad miss %u+%u lump %u+%u r=%d\n", off, len, lo, l[1], r);
#endif
            break;
        }
    }
    busy = 0;
    return r;
}

#ifdef QUAKE_XFLASH
// The level is loaded and every model precached (first frame, before it is shown): what is
// not in internal flash goes into the xFLASH file (port/xcache.c), reused when it is the same.
void port_level_ready(void)
{
    if (!xcache.on || x_level == pcache_stats.levels)
        return;
    x_level = pcache_stats.levels;
    const uint32_t lim = xcache.level_max;
    pcache_plan_x(x_lumps[2], x_lumps[3], lim);   // textures
    pcache_plan_x(x_lumps[0], x_lumps[1], lim);   // lightmaps
    for (int pass = 0; pass < 2; pass++)          // frames first, then whole models
        for (int i = 1; i < mod_numknown; i++)
        {
            model_t *m = &mod_known[i];
            if (m->type != mod_alias || !strcmp(getStringFromIndex(m->nameIdx), "progs/player.mdl"))
                continue;
            mspan_t s;
            model_span(Mod_Extradata(m), &s);
            const int st = model_state[i];
            if (pass == 0 && st == M_STREAM && s.fsize)
                pcache_plan_x(s.fmin, s.fsize, lim);
            if (pass == 1 && (st == M_STICK || st == M_UNTRIED))   // not drawn yet: whole file
                pcache_plan_x(s.base, s.end - s.base, lim);
        }
    pcache_plan_x(wad_off, wad_len, lim);         // other wad pictures (CONCHARS ...)
    uint32_t key = 2166136261u;
    for (const char *v = XB_VERSION; *v; v++)
        key = (key ^ (uint8_t) *v) * 16777619u;
    key = (key ^ ext_size) * 16777619u;
    if (pcache_commit_x(textureCacheBuffer + XSCRATCH, (uint32_t *) (textureCacheBuffer + XLIST),
                        (XSCRATCH - XLIST) / 8, key))
        Con_Printf("%s\n", xcache.msg);
}
#endif
