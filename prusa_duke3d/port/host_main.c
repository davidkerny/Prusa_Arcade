// prusa_duke3d PC host test: the engine (same sources as the firmware) with the data pack from
// a file, a scripted gamepad (port/script.c), frames dumped as PPM, logs of the tiles and the
// GRP files the engine read (tools/duke_pack.py --tiles / --files cut the pack with them).
//
//   duke-host PACK SCRIPT OUTDIR
//
// Time is virtual (33 ms per frame plus a little per clock read): every run is the same.
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "controls.h"
#include "duke_port.h"
#include "script.h"

int dn3dmain(int argc, char **argv);
void xb_ext_set_hook(void (*hook)(uint32_t ofs, uint32_t len));
void xb_inflate_set_hook(void (*hook)(uint32_t block));
void xb_ext_read(void *dest, uint32_t offset, uint32_t length);

static const char *outdir;
static uint64_t now_us;

// "internal flash" cache, recorded here, and the pack (raw tiles are read in place); in .bss
// so the engine's 32-bit casts of their addresses stay valid on a 64-bit PC (non-PIE build).
static uint8_t flash[6 << 20] __attribute__((aligned(8192)));
static uint8_t pack_buf[24 << 20] __attribute__((aligned(4096))); // read-only once loaded

static void *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *p = malloc((size_t)n + 1);
    if (fread(p, 1, (size_t)n, f) != (size_t)n) { perror(path); exit(2); }
    fclose(f);
    p[n] = 0;
    return p;
}

void *script_mem(uint32_t size) { return malloc(size); }

void script_write_file(const char *name, const void *data, uint32_t len)
{
    char p[512];
    snprintf(p, sizeof p, "%s/%s", outdir, name);
    FILE *f = fopen(p, "wb");
    if (!f || fwrite(data, 1, len, f) != len) { perror(p); exit(2); }
    fclose(f);
}

// ---------------------------------------------------------------------------
// tile-use log: which ART tiles the engine read (offsets in the GRP image), how much
// ---------------------------------------------------------------------------
#define MAXT 6144
static struct { uint32_t start, end; int pic; } tile_at[MAXT];
static int ntiles;
static uint32_t tile_reads[MAXT];
#define MAXF 512
static struct { uint32_t start, end, reads; char name[13]; } file_at[MAXF];
static int nfiles;

static void index_tiles(const uint8_t *image) // image: the 4 bytes + GRP
{
    const uint8_t *g = image + 4;
    uint32_t n;
    memcpy(&n, g + 12, 4);
    uint32_t off = 16 + 16 * n;
    for (uint32_t i = 0; i < n; i++) {
        char name[13] = {0};
        uint32_t size;
        memcpy(name, g + 16 + 16 * i, 12);
        memcpy(&size, g + 28 + 16 * i, 4);
        if (nfiles < MAXF) {
            file_at[nfiles].start = 4 + off;
            file_at[nfiles].end = 4 + off + size;
            memcpy(file_at[nfiles].name, name, 13);
            nfiles++;
        }
        if (strstr(name, ".ART")) {
            const uint8_t *a = g + off;
            int32_t start, end;
            memcpy(&start, a + 8, 4);
            memcpy(&end, a + 12, 4);
            int cnt = end - start + 1;
            uint32_t p = off + 16 + 8 * cnt;
            for (int t = 0; t < cnt; t++) {
                int16_t sx, sy;
                memcpy(&sx, a + 16 + 2 * t, 2);
                memcpy(&sy, a + 16 + 2 * cnt + 2 * t, 2);
                uint32_t sz = (uint32_t)(sx > 0 ? sx : 0) * (uint32_t)(sy > 0 ? sy : 0);
                if (sz && ntiles < MAXT && start + t < MAXT) {
                    tile_at[ntiles].start = 4 + p;
                    tile_at[ntiles].end = 4 + p + sz;
                    tile_at[ntiles].pic = start + t;
                    ntiles++;
                }
                p += sz;
            }
        }
        off += size;
    }
}

static void note_read(uint32_t ofs, uint32_t len)
{
    int lo = 0, hi = ntiles; // tile_at is sorted by start
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (tile_at[m].end <= ofs) lo = m + 1; else hi = m;
    }
    for (int i = lo; i < ntiles && tile_at[i].start < ofs + len; i++)
        tile_reads[tile_at[i].pic] += len;
    for (int i = 0; i < nfiles; i++)
        if (file_at[i].start < ofs + len && ofs < file_at[i].end) file_at[i].reads += len;
}

// inflates per tile in a frame: the frames with many get their top tiles logged
static uint32_t frame_inflates[MAXT];
static void note_inflate(uint32_t block)
{
    const uint32_t ofs = block * 4096u, len = 4096u;
    int lo = 0, hi = ntiles;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (tile_at[m].end <= ofs) lo = m + 1; else hi = m;
    }
    for (int i = lo; i < ntiles && tile_at[i].start < ofs + len; i++)
        frame_inflates[tile_at[i].pic]++;
}
static void log_frame_inflates(unsigned total)
{
    if (total >= 40) {
        printf("inflates by tile:");
        for (int k = 0; k < 8; k++) {
            int best = -1;
            for (int i = 0; i < MAXT; i++)
                if (frame_inflates[i] && (best < 0 || frame_inflates[i] > frame_inflates[best])) best = i;
            if (best < 0) break;
            printf(" %d:%u", best, frame_inflates[best]);
            frame_inflates[best] = 0;
        }
        printf("\n");
    }
    memset(frame_inflates, 0, sizeof frame_inflates);
}

static void write_tile_log(void)
{
    char p[512];
    snprintf(p, sizeof p, "%s/tiles_used.txt", outdir);
    FILE *f = fopen(p, "w");
    int n = 0;
    fprintf(f, "# tile, bytes read in the host test (tools/duke_pack.py --tiles)\n");
    for (int i = 0; i < MAXT; i++)
        if (tile_reads[i]) { fprintf(f, "%d %u\n", i, tile_reads[i]); n++; }
    fclose(f);
    printf("host: %d tiles used, log in %s\n", n, p);
    snprintf(p, sizeof p, "%s/files_used.txt", outdir);
    f = fopen(p, "w");
    fprintf(f, "# GRP file, bytes read in the host test (tools/duke_pack.py --files)\n");
    for (int i = 0; i < nfiles; i++)
        if (file_at[i].reads) fprintf(f, "%s %u\n", file_at[i].name, file_at[i].reads);
    fclose(f);
}

// ---------------------------------------------------------------------------
// platform hooks
// ---------------------------------------------------------------------------
uint32_t xb_time_us(void) { now_us += 20; return (uint32_t)now_us; }
void xb_wait_ms(uint32_t ms) { now_us += 1000ull * ms; }
static uint16_t keys_now; // the script's keys through port/controls.c (as port/xb_main.c)
uint16_t xb_keys(void) { return keys_now; }
static int32_t turn_acc; // the script's knob and mouse turning the engine has not taken yet
void xb_analog(int32_t *turn, int32_t *move, int32_t *strafe)
{
    *move = *strafe = 0;
    *turn = turn_acc;
    turn_acc = 0;
}
void xb_sound(int num, int distance) { (void)num; (void)distance; }

void xb_error(const char *msg)
{
    fflush(stdout);
    fprintf(stderr, "host: ERROR at frame %u: %s\n", script_frame_no(), msg);
    exit(1);
}

void xb_quit(void)
{
    printf("host: quit at frame %u\n", script_frame_no());
    exit(0);
}

extern uint32_t xb_stat_inflates, xb_stat_reads, xb_stat_bytes;
int xb_peak_scans, xb_peak_bunches; // set by drawrooms()
extern int32_t spritesortcnt;
extern short numModifiedWalls, numModifiedSectors, numModifiedSprites;
static int peak_sprites, peak_mwalls, peak_msectors, peak_msprites;

void xb_frame(const uint8_t *fb, const uint8_t *pal, int rows)
{
    (void)rows;
    now_us += 33333;
    printf("frame %u: %u reads, %u KB, %u inflates\n", script_frame_no() + 1, xb_stat_reads, xb_stat_bytes / 1024, xb_stat_inflates);
    log_frame_inflates(xb_stat_inflates);
    xb_stat_inflates = xb_stat_reads = xb_stat_bytes = 0;
    if (spritesortcnt > peak_sprites) peak_sprites = spritesortcnt;
    if (numModifiedWalls > peak_mwalls) peak_mwalls = numModifiedWalls;
    if (numModifiedSectors > peak_msectors) peak_msectors = numModifiedSectors;
    if (numModifiedSprites > peak_msprites) peak_msprites = numModifiedSprites;
    if (script_frame(fb, pal)) {
        write_tile_log();
        printf("host: peaks: %d walls in view (%d bunches), %d sprites in view, modified %d walls, %d sectors, %d sprites\n",
               xb_peak_scans, xb_peak_bunches, peak_sprites, peak_mwalls, peak_msectors, peak_msprites);
        printf("host: end of script at frame %u, flash cache %u KB\n", script_frame_no(), xb_flash_used() / 1024);
        fflush(stdout);
        exit(0);
    }
    const bool menu = xb_in_menu();
    if (menu) turn_acc = 0;
    else turn_acc += script_turn();
    keys_now = controls_frame(script_keys(), menu, script_frame_no() * 33u, &turn_acc);
}

// ---------------------------------------------------------------------------
// entry: the engine runs on a thread whose stack is in .bss (low addresses, see flash[])
// ---------------------------------------------------------------------------
static uint8_t engine_stack[8 << 20] __attribute__((aligned(4096)));

static void *engine_thread(void *arg)
{
    (void)arg;
    static char a0[] = "duke3d";
    static char *argv[] = {a0, 0};
    dn3dmain(1, argv);
    xb_error("dn3dmain returned");
}

int main(int argc, char **argv)
{
    if (argc != 4) { fprintf(stderr, "usage: %s PACK SCRIPT OUTDIR\n", argv[0]); return 2; }
    outdir = argv[3];
    // next-hack's "external flash" addresses (0x40000000 + 32 MB, port/nh/ext_memory.h) are the
    // STM32's peripheral space on the printer: the engine must reach them only through extMem* /
    // xb_read. Here they are a no-access mapping: any direct read or write crashes the test.
    if (mmap((void *)0x40000000, 0x02000000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE |
             MAP_FIXED_NOREPLACE, -1, 0) != (void *)0x40000000) {
        perror("host: no-access mapping at 0x40000000");
        return 2;
    }
    FILE *pf = fopen(argv[1], "rb");
    if (!pf) { perror(argv[1]); return 2; }
    const size_t pack_size = fread(pack_buf, 1, sizeof pack_buf, pf);
    fclose(pf);
    if (pack_size == sizeof pack_buf) { fprintf(stderr, "%s: too big\n", argv[1]); return 2; }
    // in flash on the printer: a write to the pack crashes the test
    if (mprotect(pack_buf, sizeof pack_buf, PROT_READ)) { perror("host: mprotect"); return 2; }
    uint8_t *pack = pack_buf;
    script_load(read_file(argv[2]));
    xb_port_init(pack, flash, sizeof flash, 1);

    uint32_t size;
    memcpy(&size, pack + 8, 4);
    uint8_t *image = malloc(size);
    xb_ext_read(image, 0, size);
    index_tiles(image);
    free(image);
    xb_ext_set_hook(note_read);
    xb_inflate_set_hook(note_inflate);

    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstack(&at, engine_stack, sizeof engine_stack);
    pthread_t t;
    pthread_create(&t, &at, engine_thread, 0);
    pthread_join(t, 0);
    return 1;
}
