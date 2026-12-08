/*
 prusa_quake: what of the pak is copied to flash, and when (policy over port/pcache.c).

 - boot: the pak directory and gfx/palette.lmp (common: kept); gfx.wad (level zone, copied
   again after every map change); the engine keeps its own copy of the colormap;
 - a map (maps/<name>.bsp, not b_*): its texture and lightmap lumps, when it is opened;
   the rest of the BSP is read from the stick while loading: the engine keeps its own copy;
 - small brush models (maps/b_*.bsp) and sprites (*.spr): whole, when opened;
 - alias models (*.mdl): when first drawn (port_model_ready), everything but MG24Quake's
   per-triangle copy of the skins; the original skins are then drawn straight from flash.
   No room left: the model is not drawn (counted in pcache_stats.models_skipped).
 Anything else (menu pictures, the BSP while it loads) is read from the stick as needed.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "quakedef.h"
#include "plat.h"

static uint8_t model_failed[MAX_MOD_KNOWN / 8];   // per level: models that did not fit

static uint32_t wad_off, wad_len;   // gfx.wad: in the level zone, copied again for every map

void port_data_init(uint32_t pak_size)
{
    ext_lo = (uint8_t *) EXT_BASE;
    ext_hi = ext_lo + pak_size;
    pcache_init(pak_size, XB_VERSION);
}

static void resident_or_die(uint32_t off, uint32_t len, int common, const char *what)
{
    int r = pcache_make_resident(off, len, common);
    if (r == -2)
    {
        plat_flash_invalidate();   // old data in the common part: rebuilt at the next start
        Sys_Error("Flash cache was stale; restart");
    }
    if (r)
        Sys_Error("%s does not fit in flash (%u KB, %d KB free)", what, len / 1024, pcache_level_free() / 1024);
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
        if (getenv("QHOST_WAD"))   // experiment
        {
            wad_off = off;
            wad_len = len;
            resident_or_die(off, len, 0, name);
        }
    }
    else if (!strncmp(name, "maps/b_", 7) || strstr(name, ".spr"))
        resident_or_die(off, len, 0, name);
    else if (!strncmp(name, "maps/", 5) && strstr(name, ".bsp"))
    {
        int32_t lumps[2 * HEADER_LUMPS];
        pcache_read(off + 4, lumps, sizeof lumps);
        resident_or_die(off + lumps[2 * LUMP_TEXTURES], lumps[2 * LUMP_TEXTURES + 1], 0, "map textures");
        resident_or_die(off + lumps[2 * LUMP_LIGHTING], lumps[2 * LUMP_LIGHTING + 1], 0, "map lightmaps");
    }
    return (byte *) (EXT_BASE + off);
}

void port_level_reset(const char *mapname)
{
    Con_DPrintf("level %s\n", mapname);
    memset(model_failed, 0, sizeof model_failed);
    pcache_level_reset();
    if (wad_len)
        resident_or_die(wad_off, wad_len, 0, "gfx.wad");
}

// Copy an alias model to flash (all but the per-triangle skins) and point its skins there.
int port_model_ready(struct model_s *m, void *hdr)
{
    aliashdr_t *ph = hdr;
    maliasskindesc_t *sd = (maliasskindesc_t *) ((byte *) ph + ph->skindesc);
    if ((uint32_t) sd[0].pCachedSkin != 0xFFFFFFFFu)
        return 0;   // done before
    int idx = m - mod_known;
    if (idx >= 0 && idx < MAX_MOD_KNOWN && (model_failed[idx / 8] & (1 << (idx & 7))))
        return -1;
    mdl_t *pmdl = (mdl_t *) ((byte *) ph + ph->model);
    uint32_t base = (uint32_t) ph->extMemAddress - EXT_BASE, fstart, flen;
    if (pcache_file_of(base, &fstart, &flen))
        Sys_Error("model not in pak");
    // the file minus [skin, originalSkin) of each skin (the per-triangle copies)
    uint32_t pos = base, end = fstart + flen;
    int ok = 1;
    for (int i = 0; i <= pmdl->numskins && ok; i++)
    {
        uint32_t cut = end, resume = end;
        for (int k = 0; k < pmdl->numskins; k++)   // next per-triangle block after pos
        {
            uint32_t s = base + sd[k].skin, o = base + sd[k].originalSkin;
            if (s >= pos && s < o && s < cut)
            {
                cut = s;
                resume = o;
            }
        }
        if (cut > pos)
            ok = !pcache_make_resident(pos, cut - pos, 0);
        pos = resume;
        if (pos >= end)
            break;
    }
    if (!ok)
    {
        if (idx >= 0 && idx < MAX_MOD_KNOWN)
            model_failed[idx / 8] |= 1 << (idx & 7);
        pcache_stats.models_skipped++;
        Con_Printf("no flash left for %s\n", getStringFromIndex(m->nameIdx));
        return -1;
    }
    for (int k = 0; k < pmdl->numskins; k++)
    {
        const uint8_t *p = pcache_flash_ptr(base + sd[k].originalSkin, pmdl->skinwidth * pmdl->skinheight);
        if (!p)
            Sys_Error("model skin not resident");
        pcache_engine_write((uint8_t *) &sd[k].pCachedSkin, &p, sizeof p);
    }
    pcache_stats.models_loaded++;
    return 0;
}
