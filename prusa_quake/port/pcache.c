/*
 prusa_quake: the game data cache (shared by the printer and the PC test).

 MG24Quake reads its PAK from 64 MB of SPI flash. The printer has only its 2 MB internal flash,
 so the converted pak stays on the USB stick and this file gives the engine:

 - "External" addresses: EXT_BASE + offset in the pak. Nothing is mapped there (the PC test
   reserves the range, the MCU faults), so only extMem*() can read them: pcache_read().
 - A cache region in internal flash: every sector from the first one after the firmware to
   the end of flash (the platform's sector table), in two zones:
     common (sectors 12-15, 64 KB): made at boot, kept: the engine's own data grows up
       (internalFlash.c: colormap, font, ...), pak ranges grow down (directory, palette);
     level (all other sectors, in up to two pieces): per map; the engine's data
       (internalFlash.c) grows up from the lowest address, pak ranges copied from the stick
       grow down from the highest (map textures and lightmaps, gfx.wad, models when first
       drawn, sprites).
 - Reads of resident ranges are memcpy from flash; anything else comes from the stick through
   a 4 KB buffer (fine while loading; counted as a miss while playing).
 - A new map erases the level part (whole sectors between the two commons).
 - The commons are written once: a header at the region start records what they were made
   from; while it matches, a boot writes the same bytes again (no-ops); otherwise the whole
   region is erased first.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "pcache.h"
#include "plat.h"
#ifdef QUAKE_XFLASH
#include "xcache.h"
#endif
#include <string.h>
#include <stdio.h>

#define XF_RANGES 176   // -xflash: big lumps go to the xFLASH file whole, CCM is short
#if defined(QUAKE_XFLASH) && !defined(XB_HOST)
#define MAX_RANGES XF_RANGES
#else
#define MAX_RANGES 192   // shareware maps need up to ~200 (8 KB lightmap pieces, textures, models)
#endif
typedef struct { uint32_t off, len; const uint8_t *flash; } range_t;
// len bit 31: the range is in the xFLASH cache file (port/xcache.c); flash = file offset
#define RX 0x80000000u
#define RL(r) ((r).len & ~RX)
#ifdef QUAKE_XFLASH
static uint32_t xfile_len;   // planned bytes of the xFLASH file (this level)
#endif

static range_t ranges[MAX_RANGES];
static int nranges;
static uint32_t pak_size;
static const pflash_sector_t *sec;
static int nsec;
static uint8_t *reg_lo;                    // first sector: holds the header
// zones: 0 = engine common, 1 = pak common, 2.. = level pieces (ascending)
#define MAX_PIECES 4
typedef struct { uint8_t *lo, *hi; } piece_t;
static piece_t ecom, pcom, piece[MAX_PIECES];
static int npieces;
static uint8_t *eng_ptr, *pak_ptr, *pcom_ptr;   // current allocation pointers
static int booting = 1;
static int playing;                        // misses count only while playing
pcache_stats_t pcache_stats __attribute__((used));

typedef struct { uint32_t magic, pak_size, pak_sum, version_sum; } header_t;
#define HDR_MAGIC 0x51434831u   // "QCH1"

static uint32_t sum32(const void *p, unsigned n, uint32_t h)
{
    const uint8_t *b = p;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}

// --- flash -------------------------------------------------------------------------------
static int blank(const uint8_t *p, uint32_t size)
{
    const uint32_t *w = (const uint32_t *) p;
    for (uint32_t n = size / 4; n; n--)
        if (*w++ != 0xFFFFFFFFu)
            return 0;
    return 1;
}

static void erase_range(uint8_t *lo, uint8_t *hi)   // whole sectors inside [lo, hi)
{
    for (int i = 0; i < nsec; i++)
        if (sec[i].base >= lo && sec[i].base + sec[i].size <= hi)
        {
            if (!blank(sec[i].base, sec[i].size))
            {
                plat_step("erase flash sector", sec[i].num);
                plat_flash_erase(i);
                pcache_stats.erases++;
                if (!blank(sec[i].base, sec[i].size))
                    plat_cache_heal("flash sector not blank after erase");
            }
        }
}

// Write words: skip equal ones, program erased ones. Anything else (old data, a write that
// did not stick) means the cache is not what we think: plat_cache_heal() erases it all and
// starts again (once; then the error screen).
static void flash_write(uint8_t *dst, const void *src, uint32_t len)
{
    const uint8_t *s = src;
    for (uint32_t i = 0; i < len; i += 4)
    {
        uint32_t want, have;
        memcpy(&want, s + i, 4);
        memcpy(&have, dst + i, 4);
        if (want == have)
            continue;
        if (have != 0xFFFFFFFFu)
        {
            pcache_stats.conflicts++;
            plat_cache_heal("flash cache: write over old data");
        }
        plat_flash_program(dst + i, (const uint8_t *) &want, 4);
        pcache_stats.programmed += 4;
        memcpy(&have, dst + i, 4);
        if (have != want)
            plat_cache_heal("flash cache: a write did not stick");
    }
}

// --- data from the stick -------------------------------------------------------------------
// Two 1 KB buffers, least recently used one refilled: the loader alternates between lumps.
#define RB 1024
static uint8_t rbuf[2][RB] PCACHE_BUF_SECTION;
static uint32_t rbuf_off[2] = {0xFFFFFFFFu, 0xFFFFFFFFu}, rbuf_len[2];
static int rbuf_last;

#ifdef XB_HOST
#include <stdlib.h>
static FILE *trace;
#endif
static void source_read(uint32_t off, void *dst, uint32_t len)
{
#ifdef XB_HOST
    if (!trace && getenv("QHOST_TRACE"))
        trace = fopen(getenv("QHOST_TRACE"), "w");
    if (trace)
        fprintf(trace, "%u %u %d\n", off, len, playing);
#endif
    if (len > RB / 2)
    {
        if (plat_data_read(off, dst, len))
            plat_fatal("USB read failed");
        pcache_stats.usb_bytes += len;
        pcache_stats.usb_reads++;
        pcache_stats.play_fetches += playing;
        return;
    }
    int b;
    for (b = 0; b < 2; b++)
        if (off >= rbuf_off[b] && off + len <= rbuf_off[b] + rbuf_len[b])
            break;
    if (b == 2)
    {
        b = 1 - rbuf_last;
        rbuf_off[b] = off & ~(uint32_t) (RB / 2 - 1);   // aligned, so that off + len fits
        rbuf_len[b] = pak_size - rbuf_off[b] < RB ? pak_size - rbuf_off[b] : RB;
        if (plat_data_read(rbuf_off[b], rbuf[b], rbuf_len[b]))
            plat_fatal("USB read failed");
        pcache_stats.usb_bytes += rbuf_len[b];
        pcache_stats.usb_reads++;
        pcache_stats.play_fetches += playing;
    }
    rbuf_last = b;
    memcpy(dst, rbuf[b] + (off - rbuf_off[b]), len);
}

// --- allocation --------------------------------------------------------------------------
// The engine stores arrays in pieces and expects consecutive stores to be contiguous: it gets
// the largest level piece alone, from its bottom. Pak ranges (each one contiguous) fill the
// other pieces first, then the top of the engine's piece.
static int eidx;                       // the engine's piece
static int porder[MAX_PIECES], pidx;   // pak pieces in the order they are used, current

static void alloc_reset(void)
{
    eidx = 0;
    for (int i = 1; i < npieces; i++)
        if (piece[i].hi - piece[i].lo > piece[eidx].hi - piece[eidx].lo)
            eidx = i;
    int n = 0;
    for (int i = npieces - 1; i >= 0; i--)
        if (i != eidx)
            porder[n++] = i;
    porder[n] = eidx;
    pidx = 0;
    pak_ptr = piece[porder[0]].hi;
    eng_ptr = piece[eidx].lo;
}

static uint8_t *alloc_engine(uint32_t size)
{
    uint8_t *top = booting ? pcom_ptr : porder[pidx] == eidx ? pak_ptr : piece[eidx].hi;
    if ((uint32_t) (top - eng_ptr) < size)
        return 0;
    eng_ptr += size;
    return eng_ptr - size;
}

static uint32_t free_bytes(void);
static uint8_t *alloc_pak(uint32_t size, int common)
{
    if (common == 1)
    {
        if ((uint32_t) (pcom_ptr - eng_ptr) < size || !booting)
            return 0;
        pcom_ptr -= size;
        return pcom_ptr;
    }
    if (!booting && free_bytes() < size + (common == 2 ? 4096 : PCACHE_ENGINE_FLOOR))
        return 0;   // keep room for the engine's own level data
    for (;;)
    {
        int p = porder[pidx];
        uint8_t *bottom = p == eidx && !booting ? eng_ptr : piece[p].lo;
        if (p == eidx && booting)
            bottom = piece[p].lo;
        if ((uint32_t) (pak_ptr - bottom) >= size)
        {
            pak_ptr -= size;
            return pak_ptr;
        }
        if (p == eidx)
            return 0;
        pak_ptr = piece[porder[++pidx]].hi;
    }
}

static uint32_t free_bytes(void)
{
    uint32_t n = 0;
    for (int k = pidx; k < npieces; k++)
    {
        int p = porder[k];
        uint8_t *hi = k == pidx ? pak_ptr : piece[p].hi;
        uint8_t *lo = p == eidx ? (booting ? piece[p].lo : eng_ptr) : piece[p].lo;
        n += hi - lo;
    }
    return n;
}

// --- ranges ----------------------------------------------------------------------------------
static const range_t *find(uint32_t off)
{
    int lo = 0, hi = nranges - 1;
    while (lo <= hi)
    {
        int mid = (lo + hi) / 2;
        if (off < ranges[mid].off)
            hi = mid - 1;
        else if (off >= ranges[mid].off + RL(ranges[mid]))
            lo = mid + 1;
        else
            return &ranges[mid];
    }
    return 0;
}

void pcache_read(uint32_t off, void *dst, uint32_t len)
{
    uint8_t *d = dst;
    if (off + len > pak_size)
        plat_fatal("read past the end of the pak");
    while (len)
    {
        const range_t *r = find(off);
        uint32_t n;
        if (r)
        {
            n = r->off + RL(*r) - off;
            if (n > len)
                n = len;
#ifdef QUAKE_XFLASH
            if (r->len & RX)
                xcache_read((uint32_t) r->flash + (off - r->off), d, n);
            else
#endif
            memcpy(d, r->flash + (off - r->off), n);
        }
        else
        {
            // up to the next resident range
            n = len;
            for (int i = 0; i < nranges; i++)
                if (ranges[i].off > off && ranges[i].off - off < n)
                    n = ranges[i].off - off;
            if (playing && !port_data_miss(off, n))
                continue;   // now resident: read it from flash
            source_read(off, d, n);
            if (playing)
            {
                pcache_stats.misses++;
                pcache_stats.miss_bytes += n;
            }
        }
        off += n;
        d += n;
        len -= n;
    }
}

const uint8_t *pcache_flash_ptr(uint32_t off, uint32_t len)
{
    const range_t *r = find(off);
    return r && !(r->len & RX) && off + len <= r->off + r->len ? r->flash + (off - r->off) : 0;
}

// Copy [off, off + len) from the stick into flash. Parts already resident are kept.
int pcache_make_resident(uint32_t off, uint32_t len, int common)
{
    if (off + len > pak_size)
        return -1;
    const range_t *r = find(off);
    if (r && off + len <= r->off + RL(*r) && !(r->len & RX))
        return 0;   // already
    if (r)
        return -1;
    if (nranges == MAX_RANGES)
    {
        pcache_stats.no_ranges++;
        return -1;
    }
#ifdef QUAKE_XFLASH
    if (xcache.on && !booting && nranges >= XF_RANGES - 48)   // 48 kept for the xFLASH file
    {
        pcache_stats.no_ranges++;
        return -1;
    }
#endif  // shortcut: ranges never overlap partly in this port (whole lumps/files)
    for (int i = 0; i < nranges; i++)
        if (ranges[i].off > off && ranges[i].off < off + len)
            return -1;
    uint32_t size = (len + 3) & ~3u;
    uint8_t *saved_ptr = pak_ptr;
    int saved_pidx = pidx;
    uint8_t *dst = alloc_pak(size, common);
    if (!dst)
    {
        pak_ptr = saved_ptr;
        pidx = saved_pidx;
        pcache_stats.no_space++;
        return -1;
    }
    static uint8_t chunk[256];
    for (uint32_t done = 0; done < size; done += sizeof chunk)
    {
        if (!(done & 0x3FFF))
            plat_step("copy to flash KB", (pcache_stats.resident_bytes + done) >> 10);
        uint32_t n = size - done < sizeof chunk ? size - done : sizeof chunk;
        uint32_t avail = len > done ? len - done : 0;
        memset(chunk, 0, sizeof chunk);
        if (avail)
            source_read(off + done, chunk, avail < n ? avail : n);
        flash_write(dst + done, chunk, n);
    }
    int i = nranges++;
    if (nranges > (int) pcache_stats.max_ranges)
        pcache_stats.max_ranges = nranges;
    while (i > 0 && ranges[i - 1].off > off)
    {
        ranges[i] = ranges[i - 1];
        i--;
    }
    ranges[i] = (range_t) {off, len, dst};
    pcache_stats.resident_bytes += size;
    return 0;
}

// --- engine flash (internalFlash.c) ----------------------------------------------------------
uint8_t *pcache_engine_alloc(uint32_t size)
{
    return alloc_engine((size + 3) & ~3u);
}

uint8_t *pcache_engine_ptr(void)
{
    return eng_ptr;
}

int pcache_engine_free(void)
{
    return booting ? ecom.hi - eng_ptr : free_bytes();
}

static uint32_t eng_level_used;
int pcache_engine_used(void)
{
    return eng_level_used;
}

void pcache_engine_write(uint8_t *dst, const void *src, uint32_t len)
{
    flash_write(dst, src, len);
}

// --- lifecycle -----------------------------------------------------------------------------------
static header_t header;

void pcache_init(uint32_t size, const char *version)
{
    pak_size = size;
    nsec = plat_flash_sectors(&sec);
    reg_lo = sec[0].base;
    // zones by sector number (sec[i].num)
    ecom.lo = pcom.lo = 0;
    npieces = 0;
    for (int i = 0; i < nsec; i++)
    {
        uint8_t *lo = sec[i].base, *hi = lo + sec[i].size;
        piece_t *z = sec[i].num >= 12 && sec[i].num <= 16 ? &ecom : 0;
        if (!z)
        {
            if (npieces && piece[npieces - 1].hi == lo)
                piece[npieces - 1].hi = hi;
            else if (npieces < MAX_PIECES)
                piece[npieces++] = (piece_t) {lo, hi};
            continue;
        }
        if (!z->lo)
            z->lo = lo;
        z->hi = hi;
    }
    if (!ecom.lo || !npieces)
        plat_fatal("flash cache: sectors 12-16 missing");
    pcom = ecom;
    // what the commons are made of: the pak (size + directory position) and the version
    uint8_t h[12];
    if (plat_data_read(0, h, sizeof h))
        plat_fatal("cannot read the pak");
    uint32_t dirofs, dirlen;
    memcpy(&dirofs, h + 4, 4);
    memcpy(&dirlen, h + 8, 4);
    header.magic = HDR_MAGIC;
    header.pak_size = size;
    header.pak_sum = sum32(h, sizeof h, 2166136261u);
    header.version_sum = sum32(version, strlen(version), 2166136261u);
    // Rebuilt at every start: nothing from an earlier start is trusted (a cut or crashed
    // write, data of another build or another stick). The header is the commit marker,
    // written last (pcache_set_common). Erasing skips sectors that are blank already.
    erase_range(ecom.lo, ecom.hi);
    booting = 1;
    pcom_ptr = pcom.hi;
    alloc_reset();
    eng_ptr = ecom.lo + sizeof header;
    for (int i = 0; i < npieces; i++)   // the level zone is used from the start (gfx.wad)
        erase_range(piece[i].lo, piece[i].hi);
    nranges = 0;
    // the pak directory, for pcache_find_file()
    if (pcache_make_resident(dirofs, dirlen, 1))
        plat_fatal("pak directory does not fit the flash cache");
}

void pcache_set_common(void)   // boot data is in: what follows is per level
{
    booting = 0;
    flash_write(ecom.lo, &header, sizeof header);   // commit marker: last
    pcache_stats.engine_common = eng_ptr - ecom.lo;
    pcache_stats.pak_common = pcom.hi - pcom_ptr;
    eng_ptr = piece[eidx].lo;
}

void pcache_level_reset(void)
{
    if (booting)
        return;
    int k = 0;   // keep the common ranges
    for (int i = 0; i < nranges; i++)
        if (ranges[i].flash >= pcom.lo && ranges[i].flash < pcom.hi)
            ranges[k++] = ranges[i];
    nranges = k;
#ifdef QUAKE_XFLASH
    xfile_len = 0;
#endif
    alloc_reset();
    playing = 0;
    pcache_stats.levels++;
    pcache_stats.play_fetches = pcache_stats.not_resident = pcache_stats.misses = pcache_stats.miss_bytes = pcache_stats.model_bytes = pcache_stats.models_loaded = pcache_stats.models_streamed = pcache_stats.models_skipped = 0;
    pcache_stats.resident_bytes = pcache_stats.pak_common;
    for (int i = 0; i < npieces; i++)
        erase_range(piece[i].lo, piece[i].hi);
}

void pcache_level_loaded(void)   // what the engine stored for this level
{
    eng_level_used = eng_ptr - piece[eidx].lo;
}

void pcache_playing(int on)
{
    if (on && !playing)
        pcache_level_loaded();
    playing = on;
}

int pcache_level_free(void)
{
    return free_bytes();
}

// The pak file holding offset off: its start and length (directory is resident).
int pcache_file_of(uint32_t off, uint32_t *start, uint32_t *len)
{
    uint8_t h[12];
    pcache_read(0, h, sizeof h);
    uint32_t dirofs, dirlen;
    memcpy(&dirofs, h + 4, 4);
    memcpy(&dirlen, h + 8, 4);
    for (uint32_t i = 0; i < dirlen / 64; i++)
    {
        int32_t pos_len[2];
        pcache_read(dirofs + i * 64 + 56, pos_len, 8);
        if (off >= (uint32_t) pos_len[0] && off < (uint32_t) (pos_len[0] + pos_len[1]))
        {
            *start = pos_len[0];
            *len = pos_len[1];
            return 0;
        }
    }
    return -1;
}

uint32_t pcache_find_file(const char *name, uint32_t *len)
{
    uint8_t h[12];
    pcache_read(0, h, sizeof h);
    uint32_t dirofs, dirlen;
    memcpy(&dirofs, h + 4, 4);
    memcpy(&dirlen, h + 8, 4);
    for (uint32_t i = 0; i < dirlen / 64; i++)
    {
        const uint8_t *e = pcache_flash_ptr(dirofs + i * 64, 64);
        if (e && !strncmp((const char *) e, name, 56))
        {
            int32_t pos_len[2];
            memcpy(pos_len, e + 56, 8);
            *len = pos_len[1];
            return pos_len[0];
        }
    }
    return 0xFFFFFFFFu;
}

// --- xFLASH cache file (port/xcache.c) -----------------------------------------------------
void pcache_stick_read(uint32_t off, void *dst, uint32_t len)
{
    source_read(off, dst, len);
}

// A copy of src in the level zone (read-only data the policy needs while playing).
const void *pcache_store(const void *src, uint32_t len)
{
    uint32_t size = (len + 3) & ~3u;
    if (!size || free_bytes() < size + 4096)   // small (block map): may use the engine floor
        return 0;
    uint8_t *saved_ptr = pak_ptr;
    int saved_pidx = pidx;
    uint8_t *dst = alloc_pak(size, 2);
    if (!dst)
    {
        pak_ptr = saved_ptr;
        pidx = saved_pidx;
        return 0;
    }
    static uint8_t tail[4];
    flash_write(dst, src, len & ~3u);
    if (len & 3)
    {
        memset(tail, 0, 4);
        memcpy(tail, (const uint8_t *) src + (len & ~3u), len & 3);
        flash_write(dst + (len & ~3u), tail, 4);
    }
    return dst;
}

#ifdef QUAKE_XFLASH
// The parts of [off, off + len) not in internal flash: into the xFLASH file plan (as long as
// it stays under limit and there are free ranges).
void pcache_plan_x(uint32_t off, uint32_t len, uint32_t limit)
{
    const uint32_t end = off + len;
    while (off < end)
    {
        const range_t *r = find(off);
        if (r)   // covered: skip to its end
        {
            off = r->off + RL(*r);
            continue;
        }
        uint32_t n = end - off;   // gap up to the next range
        for (int i = 0; i < nranges; i++)
            if (ranges[i].off > off && ranges[i].off - off < n)
                n = ranges[i].off - off;
        if (xfile_len + n > limit)
            return;
        int j = 0;   // the range just before off: extend it if it is the file's last one
        while (j < nranges && ranges[j].off < off)
            j++;
        if (j && (ranges[j - 1].len & RX) && ranges[j - 1].off + RL(ranges[j - 1]) == off &&
            (uint32_t) (uintptr_t) ranges[j - 1].flash + RL(ranges[j - 1]) == xfile_len)
        {
            ranges[j - 1].len += n;
            xfile_len += n;
            off += n;
            continue;
        }
        if (nranges == XF_RANGES)
            return;
        int i = nranges++;
        while (i > 0 && ranges[i - 1].off > off)
        {
            ranges[i] = ranges[i - 1];
            i--;
        }
        ranges[i] = (range_t) {off, n | RX, (const uint8_t *) (uintptr_t) xfile_len};
        xfile_len += n;
        off += n;
    }
}

static void drop_x(void)
{
    int k = 0;
    for (int i = 0; i < nranges; i++)
        if (!(ranges[i].len & RX))
            ranges[k++] = ranges[i];
    nranges = k;
    xfile_len = 0;
}

// Write (or reuse) the planned file; on failure the planned ranges stay on the stick.
int pcache_commit_x(void *scratch, uint32_t *ol, int max_items, uint32_t key)
{
    int n = 0;
    for (uint32_t pos = 0; pos < xfile_len && n < max_items; n++)   // in file order
    {
        int k;
        for (k = 0; k < nranges; k++)
            if ((ranges[k].len & RX) && (uint32_t) (uintptr_t) ranges[k].flash == pos)
                break;
        if (k == nranges)
            break;
        ol[2 * n] = ranges[k].off;
        ol[2 * n + 1] = RL(ranges[k]);
        key = (key ^ ranges[k].off) * 16777619u;
        key = (key ^ ranges[k].len) * 16777619u;
        pos += RL(ranges[k]);
    }
    int r = xfile_len && n < max_items ? xcache_commit(scratch, ol, n, key, pcache_stick_read, pcache_store) : -1;
#ifdef XB_HOST
    printf("xplan %u B in %d ranges (of %d), commit %d: %s\n", xfile_len, n, nranges, r, xcache.msg);
#endif
    if (r)
        drop_x();
    pcache_stats.x_bytes = r ? 0 : xfile_len;
    xfile_len = 0;
    return r;
}
#endif
