// prusa_duke3d: next-hack's MGM240 port API (port/nh/*.h) for the engine, on any platform
// (port/duke_port.h). Replaces his Port/ folder: external SPI flash, internal flash cache,
// display buffer, gamepad, sound, CRC.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "duke_port.h"
#include "graphics.h" // before duke3d.h: build.h leaves #pragma pack(4) on
#include "ext_memory.h"
#include "duke3d.h"
#include "internalFlash.h"
#include "port/keyboard.h"
#include "audiolib/fx_man.h"
#include "audiolib/music.h"
#include "zlib.h"

// ---------------------------------------------------------------------------
// "External flash": the GRP image of the data pack, read by 4 KB block.
// Pack layout (little endian, tools/duke_pack.py):
//   0  "DN3DPAK1"
//   8  u32 image size (the virtual flash image: 4 bytes + the converted GRP)
//  12  u32 block count N
//  16  u32 offset of the flash cache image in the pack (0 = none)
//  20  u32 size of the flash cache image
//  24  N x u32 block entries: pack offset << 2 | kind
//      kind 0: all zero, 1: raw, 2: raw deflate (zlib), 3: all 0xFF (a tile left out)
// ---------------------------------------------------------------------------
#define XB_BLOCK 4096u
#ifndef XB_SLOTS
#define XB_SLOTS 4 // decompressed blocks kept in RAM
#endif

static const uint8_t *pack;
static const uint32_t *blocks;
static uint32_t nblocks;
uint32_t xb_ext_pos;

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

#ifdef XB_HOST
static void (*ext_hook)(uint32_t ofs, uint32_t len);
void xb_ext_set_hook(void (*hook)(uint32_t ofs, uint32_t len)) { ext_hook = hook; }
#endif

// zlib's inflate on one block, state in a static arena (no malloc).
static uint8_t z_arena[7300] __attribute__((aligned(8)));
static unsigned z_used;
static voidpf z_alloc(voidpf o, uInt n, uInt size)
{
    (void)o;
    const unsigned need = (n * size + 7) & ~7u;
    if (z_used + need > sizeof z_arena) return Z_NULL;
    void *p = z_arena + z_used;
    z_used += need;
    return p;
}
static void z_free(voidpf o, voidpf p) { (void)o; (void)p; }

static void inflate_block(uint32_t b, uint8_t *out)
{
    static z_stream z;
    static int ready;
    if (!ready) {
        z.zalloc = z_alloc;
        z.zfree = z_free;
        if (inflateInit2(&z, -15) != Z_OK) xb_error("inflateInit");
        ready = 1;
    } else if (inflateReset(&z) != Z_OK) xb_error("inflateReset");
    z.next_in = (Bytef *)pack + (blocks[b] >> 2);
    z.avail_in = 2 * XB_BLOCK; // a deflated block is never bigger than this; it ends itself
    z.next_out = out;
    z.avail_out = XB_BLOCK;
    if (inflate(&z, Z_FINISH) != Z_STREAM_END || z.avail_out) xb_error("data pack: bad compressed block");
}

static uint8_t slot_data[XB_SLOTS][XB_BLOCK] __attribute__((aligned(4)));
static uint32_t slot_block[XB_SLOTS] = {[0 ... XB_SLOTS - 1] = ~0u};
static uint8_t slot_next;

static const uint8_t *block_data(uint32_t b)
{
    switch (blocks[b] & 3) {
    case 1: return pack + (blocks[b] >> 2);
    case 2: break;
    default: return 0;
    }
    for (int i = 0; i < XB_SLOTS; i++)
        if (slot_block[i] == b) return slot_data[i];
    const int i = slot_next++ % XB_SLOTS; // round robin
    slot_block[i] = b;
    inflate_block(b, slot_data[i]);
    return slot_data[i];
}

void xb_ext_read(void *dest, uint32_t ofs, uint32_t len)
{
    uint8_t *d = dest;
#ifdef XB_HOST
    if (ext_hook) ext_hook(ofs, len); // tile-use log
#endif
    while (len) {
        const uint32_t b = ofs / XB_BLOCK, o = ofs % XB_BLOCK;
        uint32_t n = XB_BLOCK - o;
        if (n > len) n = len;
        const uint8_t *src = b < nblocks ? block_data(b) : 0;
        if (src)
            memcpy(d, src + o, n);
        else // erased flash (the settings/savegame area past the image), or a left-out tile
            memset(d, b >= nblocks || (blocks[b] & 3) == 3 ? 0xFF : 0, n);
        d += n;
        ofs += n;
        len -= n;
    }
}

// The pack address of [ofs, ofs + len) if it is stored raw in one piece, else NULL.
static const uint8_t *ext_direct(uint32_t ofs, uint32_t len)
{
    const uint32_t first = ofs / XB_BLOCK, last = (ofs + len - 1) / XB_BLOCK;
    if (last >= nblocks) return 0;
    for (uint32_t b = first; b <= last; b++)
        if ((blocks[b] & 3) != 1 || (blocks[b] >> 2) != (blocks[first] >> 2) + (b - first) * XB_BLOCK) return 0;
    return pack + (blocks[first] >> 2) + ofs % XB_BLOCK;
}

// ---------------------------------------------------------------------------
// "Internal flash": next-hack's run-time cache (tables, tile index, level data). Recorded
// by tools/cachegen (and the host test); on the printer every store must match the image,
// nothing is written.
// ---------------------------------------------------------------------------
static uint8_t *fl_base, *fl_end, *fl_cur, *fl_common;
static int fl_record;

static void *fl_take(uint32_t size, void *caller)
{
    uint8_t *p = fl_cur;
    if (fl_record) // the cachegen log: what takes the space
        printf("flash +%u %u %p\n", (unsigned)(p - fl_base), (unsigned)size, caller);
    if (size > (uint32_t)(fl_end - fl_cur)) {
        char m[80];
        snprintf(m, sizeof m, "flash cache full: %u + %u > %u", (unsigned)(fl_cur - fl_base),
                 (unsigned)size, (unsigned)(fl_end - fl_base));
        xb_error(m);
    }
    fl_cur += (size + 3) & ~3u;
    return p;
}

static void fl_put(uint8_t *at, const void *buf, uint32_t size)
{
    if (isOnExternalFlash(buf)) { // next-hack stores GRP data (palette, lookups) straight to flash
        uint8_t tmp[256];
        for (uint32_t done = 0; done < size; done += sizeof tmp) {
            uint32_t n = size - done < sizeof tmp ? size - done : sizeof tmp;
            xb_ext_read(tmp, xb_ext_ofs((uintptr_t)buf + done), n);
            fl_put(at + done, tmp, n);
        }
        return;
    }
    if (fl_record)
        memmove(at, buf, size);
    else if (memcmp(at, buf, size)) {
        char m[96];
        snprintf(m, sizeof m, "flash cache differs at +%u (%u B): rebuild the data pack",
                 (unsigned)(at - fl_base), (unsigned)size);
        xb_error(m);
    }
}

static void *store(const void *buffer, int size, void *caller)
{
    if (isOnExternalFlash(buffer)) { // GRP data stored raw in the pack: use it where it is
        const uint8_t *d = ext_direct(xb_ext_ofs((uintptr_t)buffer), (uint32_t)size);
        if (d) return (void *)d;
    }
    uint8_t *p = fl_take(size, caller);
    fl_put(p, buffer, size);
    return p;
}
void *storeToInternalFlash(const void *buffer, int size) { return store(buffer, size, __builtin_return_address(0)); }
void *storeToInternalFlashAlign(const void *buffer, int size) { return store(buffer, size, __builtin_return_address(0)); } // fl_take aligns
void storeToInternalFlashAndFree(void **buffer, int size)
{
    void *p = *buffer;
    *buffer = store(p, size, __builtin_return_address(0));
    free(p);
}
void *reserveInternalFlashSize(uint32_t size)
{
    uint8_t *p = fl_take(size, __builtin_return_address(0));
    if (fl_record) memset(p, 0xFF, size); // erased, as next-hack's reserve
    return p;
}
void *storeToInternalFlashAtPointer(const void *buffer, const void *flashPos, int size)
{
    uint8_t *at = (uint8_t *)flashPos;
    if (at < fl_base || at + size > fl_end)
        xb_error("flash cache: store outside the cache");
    fl_put(at, buffer, size);
    return at;
}
const void *xb_store_base(const void *buffer, int size)
{
    uint8_t *p = fl_take(size, __builtin_return_address(0));
    if (fl_record) memmove(p, buffer, size);
    return p;
}
const void *xb_store_base_at(const void *buffer, const void *flashPos, int size)
{
    if (fl_record) memmove((void *)flashPos, buffer, size);
    return flashPos;
}
void *getCurrentInternalFlashPtr(void) { return fl_cur; }
void internalFlashInit(void) { fl_cur = fl_base; }
int internalFlashSpaceLeft(void) { return (int)(fl_end - fl_cur); }
void internalFlashSetCommonZone(void) { fl_common = fl_cur; }
// One level per build: every level load (any skill, restarts) lays out the same zone.
void internalFlashResetToCommonZoneEnd(void) { fl_cur = fl_common; }
uint32_t xb_flash_used(void) { return (uint32_t)(fl_cur - fl_base); }

void xb_port_init(const uint8_t *p, uint8_t *flash, uint32_t flash_size, int record)
{
    if (memcmp(p, XB_PACK_MAGIC, 8)) xb_error("no data pack (build with make GRP=... bbf)");
    pack = p;
    nblocks = rd32(p + 12);
    blocks = (const uint32_t *)(p + 24);
    fl_base = fl_cur = fl_common = flash;
    fl_end = flash + flash_size;
    fl_record = record;
}

// ---------------------------------------------------------------------------
// Display, input, time
// ---------------------------------------------------------------------------
displayData_t displayData;
static uint8_t pal_bgra[1024];

void *getDisplayFrameBuffer(int num) { (void)num; return displayData.displayFrameBuffer[0]; }
void xb_set_palette(const uint8_t *bgra) { memcpy(pal_bgra, bgra, sizeof pal_bgra); }
void startDisplayRefresh(uint8_t bufferNumber, unsigned int rowsToUpdate)
{
    (void)bufferNumber;
    xb_frame(displayData.displayFrameBuffer[0], pal_bgra, rowsToUpdate > SCREEN_HEIGHT ? SCREEN_HEIGHT : rowsToUpdate);
}
void displayPrintln(bool update, const char *format, ...)
{
    (void)update;
    va_list v;
    va_start(v, format);
    vprintf(format, v);
    va_end(v);
    printf("\n");
}
uint8_t readpixel(uint8_t *location) { return *location; }

unsigned int I_GetTimeMicrosecs(void) { return xb_time_us(); }
void delay(uint32_t milliseconds) { xb_wait_ms(milliseconds); }
void initKeyboard(void) {}
void getKeys(uint16_t *keys) { *keys = xb_keys(); }
void getAnalogInput(int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry)
{
    int32_t turn, move, strafe;
    xb_analog(&turn, &move, &strafe);
    *lx = strafe;
    *ly = move;
    *rx = turn;
    *ry = 0;
}
int xb_in_menu(void)
{
    const int gm = ps[myconnectindex].gm;
    return (gm & MODE_MENU) || !(gm & MODE_GAME);
}
void xb_engine_error(void) { xb_error("engine error (see log)"); }

static uint32_t crc32_sw(const uint8_t *p, uint32_t n, uint32_t crc)
{
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}
void crc32Init(void) {}
uint32_t crc32Compute(uint8_t *payload, uint32_t length) { return crc32_sw(payload, length, 0); }

// ---------------------------------------------------------------------------
// Sound: no digitized sound and no OPL2 music; the platform may beep (xb_sound).
// ---------------------------------------------------------------------------
void updateAudio(void) {}
void loadtmb(char *name) { (void)name; }
void PlayMusic(const char *filename) { (void)filename; }
int FX_Init(int a, int b, int c, int d, int e) { (void)a; (void)b; (void)c; (void)d; (void)e; return FX_Ok; }
void FX_SetVolume(int v) { (void)v; }
void FX_SetReverseStereo(int s) { (void)s; }
void FX_SetReverb(int r) { (void)r; }
void FX_SetReverbDelay(int d) { (void)d; }
int FX_VoiceAvailable(int p) { (void)p; return 1; }
int FX_PlayLoopedWAV(uint8_t *ptr, int32_t ls, int32_t le, int32_t po, int32_t vol, int32_t l, int32_t r,
                     int32_t prio, uint32_t num)
{
    (void)ptr; (void)ls; (void)le; (void)po; (void)vol; (void)l; (void)r; (void)prio; (void)num;
    return FX_Warning; // looped ambience: not on a beeper
}
int FX_PlayWAV3D(uint8_t *ptr, int32_t po, int32_t angle, int32_t distance, int32_t prio, uint32_t num)
{
    (void)ptr; (void)po; (void)angle; (void)prio;
    xb_sound((int)num, distance);
    return FX_Warning; // no voice: the game keeps no handle
}
int32_t FX_Pan3D(int h, int a, int d) { (void)h; (void)a; (void)d; return FX_Ok; }
int32_t FX_StopSound(int h) { (void)h; return FX_Ok; }
int32_t FX_StopAllSounds(void) { return FX_Ok; }
int MV_VoicePlaying(int h) { (void)h; return 0; }
void waitForVoiceEnd(int v, int maxDelay, void (*f)(void)) { (void)v; (void)maxDelay; (void)f; }
void setSoundNum(int sound, unsigned int num) { (void)sound; (void)num; }
int getSoundNum(int sound) { (void)sound; return 0; }
int getNumSoundForOwner(int i) { (void)i; return 0; }
int getSoundOwnerFromSoundNum(int n) { (void)n; return -1; }
int getVoiceSoundOwner(int v) { (void)v; return -1; }
int getVoiceSoundNum(int v) { (void)v; return -1; }
void setVoiceSoundOwner(int v, int o) { (void)v; (void)o; }
int MUSIC_Init(int c, int a) { (void)c; (void)a; return 0; }
int MUSIC_Shutdown(void) { return 0; }
void MUSIC_SetVolume(int v) { (void)v; }
void MUSIC_Continue(void) {}
void MUSIC_Pause(void) {}
int MUSIC_StopSong(void) { return 0; }
void MUSIC_StopFade(void) {}
