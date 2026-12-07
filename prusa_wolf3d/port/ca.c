// prusa_wolf3d: the cache manager (engine/id_ca.h) on the packed game data in flash
// (tools/wolf_data.py). Graphics, sounds, music, walls and sprites are used where they
// are; only the two planes of the current map are expanded into RAM.
#include "wl_def.h"
#include "xb_port.h"

enum { SEC_INFO, SEC_PAGES, SEC_MAPS, SEC_GFX, SEC_GFXDICT, SEC_SOUNDS, SEC_MUSIC, SEC_NAMES, NUM_SEC };

static word mapplane[MAPPLANES][MAPAREA] XB_CCM; // the current map (16 KB)
word *mapsegs[MAPPLANES] = { mapplane[0], mapplane[1] };
const maptype *mapheaderseg[NUMMAPS];
const byte *grsegs[NUMCHUNKS];
const huffnode *xb_grhuffman;

static const byte *pack;
static uint32_t pack_len;
static word rlewtag;

static uint32_t rd32 (const byte *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

// entry 'index' of section 'sec': pointer and length (NULL if missing)
static const byte *entry (int sec, int index, uint32_t *length)
{
    const byte *s = pack + rd32(pack + 20 + 4 * sec);
    const uint32_t count = rd32(s);
    uint32_t off = 0, len = 0;
    if (index >= 0 && (uint32_t)index < count)
    {
        off = rd32(s + 4 + 8 * index);
        len = rd32(s + 8 + 8 * index);
    }
    if (length) *length = len;
    return (off && len && off + len <= pack_len) ? pack + off : NULL;
}

static int section_count (int sec)
{
    return (int)rd32(pack + rd32(pack + 20 + 4 * sec));
}

void CA_Startup (void)
{
    pack = xb_pack(&pack_len);
    if (!pack || pack_len < 64 || memcmp(pack, "W3DPACK1", 8) || rd32(pack + 16) != NUM_SEC)
        Quit ("No game data in the firmware (build it with DATA=...)");

    uint32_t len;
    const byte *info = entry(SEC_INFO, 0, &len);
    if (!info || len < 12)
        Quit ("Game data: no info block");
    rlewtag = ReadShort((void *)(info + 6));
    const uint32_t variant = rd32(info + 8);
#if defined(UPLOAD)
    const uint32_t want = 1;
#elif defined(GOODTIMES)
    const uint32_t want = 2;
#else
    const uint32_t want = 4;
#endif
    if (variant != want)
        Quit ("Game data of another version (%u, built for %u)", (unsigned)variant, (unsigned)want);

    for (int i = 0; i < NUMMAPS; i++)
        mapheaderseg[i] = (const maptype *) entry(SEC_MAPS, i, NULL);

    if (section_count(SEC_GFX) != NUMCHUNKS)
        Quit ("Game data has %d graphics chunks, the engine %d", section_count(SEC_GFX), NUMCHUNKS);
    for (int i = 0; i < NUMCHUNKS; i++)
        grsegs[i] = entry(SEC_GFX, i, NULL);
    xb_grhuffman = (const huffnode *) entry(SEC_GFXDICT, 0, NULL);
    if (!xb_grhuffman || !grsegs[STRUCTPIC])
        Quit ("Game data: no graphics");
}

void CA_Shutdown (void) {}

void CA_LoadAllSounds (void) {}

const byte *CA_PCSound (int sound, word *priority, uint32_t *length)
{
    uint32_t len;
    const byte *p = entry(SEC_SOUNDS, sound, &len);
    if (!p || len < 8)
        return NULL;
    *priority = ReadShort((void *)p);
    *length = len - 4;
    return p + 4;
}

const byte *CA_Music (int song, uint32_t *length)
{
    return entry(SEC_MUSIC, song, length);
}

const byte *CA_Page (int page, uint32_t *length)
{
    return entry(SEC_PAGES, page, length);
}

int CA_NumPages (void)
{
    return section_count(SEC_PAGES);
}

int CA_SpriteStart (void)
{
    return ReadShort((void *)(entry(SEC_INFO, 0, NULL) + 2));
}

/*
============================================================================

                    COMPRESSION routines (as in id_ca.c)

============================================================================
*/

#define NEARTAG 0xa7
#define FARTAG  0xa8

static void CAL_CarmackExpand (const byte *inptr, word *dest, int length)
{
    word ch, chhigh, count, offset;
    word *copyptr, *outptr = dest;

    length /= 2;
    while (length > 0)
    {
        ch = ReadShort((void *)inptr);
        inptr += 2;
        chhigh = ch >> 8;
        if (chhigh == NEARTAG || chhigh == FARTAG)
        {
            count = ch & 0xff;
            if (!count)
            {                               // have to insert a word containing the tag byte
                ch |= *inptr++;
                *outptr++ = ch;
                length--;
                continue;
            }
            if (chhigh == NEARTAG)
            {
                offset = *inptr++;
                copyptr = outptr - offset;
            }
            else
            {
                offset = ReadShort((void *)inptr);
                inptr += 2;
                copyptr = dest + offset;
            }
            length -= count;
            if (length < 0)
                return;
            while (count--)
                *outptr++ = *copyptr++;
        }
        else
        {
            *outptr++ = ch;
            length--;
        }
    }
}

void CA_RLEWexpand (const word *source, word *dest, int32_t length, word rlewtag)
{
    word value, count, i;
    word *end = dest + length / 2;

    do
    {
        value = *source++;
        if (value != rlewtag)
            *dest++ = value;
        else
        {
            count = *source++;
            value = *source++;
            for (i = 1; i <= count && dest < end; i++)
                *dest++ = value;
        }
    }
    while (dest < end);
}

/*
======================
=
= CA_CacheMap
=
= The Carmack expansion needs a buffer of up to 8 KB: the actor map, which
= SetupGameLevel clears right after this anyway.
=
======================
*/

void CA_CacheMap (int mapnum)
{
    const maptype *hdr = mapheaderseg[mapnum];
    if (!hdr)
        Quit ("CA_CacheMap: map %d is not in the game data", mapnum);
    if (hdr->width != MAPSIZE || hdr->height != MAPSIZE)
        Quit ("CA_CacheMap: Map not %u*%u!", MAPSIZE, MAPSIZE);

    word *buffer = (word *) actorat;
    const byte *plane = (const byte *)(hdr + 1);
    for (int i = 0; i < MAPPLANES; i++)
    {
        const word expanded = ReadShort((void *)plane);
        if (expanded > sizeof(actorat))
            Quit ("CA_CacheMap: map %d plane %d too big", mapnum, i);
        CAL_CarmackExpand(plane + 2, buffer, expanded);
        CA_RLEWexpand(buffer + 1, mapsegs[i], MAPAREA * sizeof(word), rlewtag);
        plane += hdr->planelength[i];
    }
    memset(actorat, 0, sizeof(actorat));
}
