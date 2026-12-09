/*
 prusa_quake PC test: an 8 MB W25Q64 image like an xBuddy's after the official firmware:
 blocks 0-66 (crash dump, error message, power panic) with a pattern, littlefs v2.8 at
 0x43000 (official config, 1981 blocks) with official-like files (resources ~2 MB,
 /resources_revision, phase stepping, E2EE key).
   mkxflash make IMG [res_KB]   create (res_KB: size of /res/qoi.data, default 1200)
   mkxflash check IMG           blocks 0-66 unchanged, every official file unchanged,
                                nothing else in the fs but /quake; prints free space
 Copyright (C) 2026 prusa_quake. GPL v3.
 */
#include "lfs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BASE 0x43000u
static uint8_t img[0x800000];

static int rd(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, void *buf, lfs_size_t n)
{ (void) c; memcpy(buf, img + BASE + b * 4096 + o, n); return 0; }
static int pr(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, const void *buf, lfs_size_t n)
{ (void) c; for (lfs_size_t i = 0; i < n; i++) img[BASE + b * 4096 + o + i] &= ((const uint8_t *) buf)[i]; return 0; }
static int er(const struct lfs_config *c, lfs_block_t b) { (void) c; memset(img + BASE + b * 4096, 0xFF, 4096); return 0; }
static int sy(const struct lfs_config *c) { (void) c; return 0; }
static uint8_t rb[512], pb[512], lb[16];
static const struct lfs_config cfg = {
    .read = rd, .prog = pr, .erase = er, .sync = sy, .read_size = 1, .prog_size = 1, .block_size = 4096,
    .block_count = 1981, .block_cycles = 500, .cache_size = 512, .lookahead_size = 16, .read_buffer = rb,
    .prog_buffer = pb, .lookahead_buffer = lb, .name_max = 0, .file_max = 0, .attr_max = 0, .metadata_max = 4096,
};
static lfs_t lfs;
static unsigned res_kb = 1200;
static struct { const char *name; unsigned size; } files[] = {
    {"/resources_revision", 32}, {"/res/qoi.data", 0}, {"/res/lang/cs.mo", 150000}, {"/res/lang/de.mo", 150000},
    {"/res/web/index.html", 20000}, {"/res/web/main.js", 250000}, {"/res/esp/uart_wifi.bin", 300000},
    {"/phase_step_x_fwd", 1024}, {"/phase_step_y_fwd", 1024}, {"/e2ee/printer/pk.der", 1200},
};
#define NF (int) (sizeof files / sizeof files[0])

static uint8_t byte_of(const char *name, unsigned i)
{
    unsigned h = 2166136261u;
    for (; *name; name++) h = (h ^ (uint8_t) *name) * 16777619u;
    return (uint8_t) ((h + i * 2654435761u) >> 13);
}
static unsigned fsize(int k) { return files[k].size ? files[k].size : res_kb * 1024; }

int main(int argc, char **argv)
{
    if (argc < 3) return fprintf(stderr, "usage: mkxflash make|check IMG [res_KB]\n"), 2;
    if (argc > 3 && !strcmp(argv[1], "make")) res_kb = atoi(argv[3]);
    if (!strcmp(argv[1], "make"))
    {
        memset(img, 0xFF, sizeof img);
        for (unsigned i = 0; i < BASE; i++) img[i] = (uint8_t) (i * 7 + 3);
        if (lfs_format(&lfs, &cfg) || lfs_mount(&lfs, &cfg)) return puts("format failed"), 1;
        const char *dirs[] = {"/res", "/res/lang", "/res/web", "/res/esp", "/e2ee", "/e2ee/printer"};
        for (unsigned i = 0; i < sizeof dirs / sizeof *dirs; i++) lfs_mkdir(&lfs, dirs[i]);
        static uint8_t buf[4096];
        for (int k = 0; k < NF; k++)
        {
            lfs_file_t f;
            if (lfs_file_open(&lfs, &f, files[k].name, LFS_O_WRONLY | LFS_O_CREAT)) return printf("open %s\n", files[k].name), 1;
            for (unsigned o = 0; o < fsize(k); o += sizeof buf)
            {
                unsigned n = fsize(k) - o < sizeof buf ? fsize(k) - o : sizeof buf;
                for (unsigned i = 0; i < n; i++) buf[i] = byte_of(files[k].name, o + i);
                if (lfs_file_write(&lfs, &f, buf, n) != (lfs_ssize_t) n) return puts("write failed"), 1;
            }
            lfs_file_close(&lfs, &f);
        }
        printf("image: %d files, %d of 1981 blocks used\n", NF, (int) lfs_fs_size(&lfs));
        lfs_unmount(&lfs);
        FILE *o = fopen(argv[2], "wb");
        return !o || fwrite(img, 1, sizeof img, o) != sizeof img;
    }
    FILE *in = fopen(argv[2], "rb");
    if (!in || fread(img, 1, sizeof img, in) != sizeof img) return puts("cannot read image"), 1;
    int bad = 0;
    for (unsigned i = 0; i < BASE; i++)
        if (img[i] != (uint8_t) (i * 7 + 3)) { printf("FAIL: blocks 0-66 changed at %06x\n", i); bad = 1; break; }
    if (lfs_mount(&lfs, &cfg)) return puts("FAIL: lfs does not mount"), 1;
    for (int k = 0; k < NF; k++)
    {
        lfs_file_t f;
        uint8_t c;
        const int opened = !lfs_file_open(&lfs, &f, files[k].name, LFS_O_RDONLY);
        int ok = opened && lfs_file_size(&lfs, &f) == (lfs_soff_t) fsize(k);
        for (unsigned i = 0; ok && i < fsize(k); i++)
            ok = lfs_file_read(&lfs, &f, &c, 1) == 1 && c == byte_of(files[k].name, i);
        if (opened) lfs_file_close(&lfs, &f);
        if (!ok && !(argc > 3 && !strcmp(argv[3], "norev") && k == 0)) { printf("FAIL: %s changed or missing\n", files[k].name); bad = 1; }
    }
    lfs_dir_t d;
    struct lfs_info info;
    lfs_dir_open(&lfs, &d, "/");
    while (lfs_dir_read(&lfs, &d, &info) > 0)
    {
        const char *ok[] = {".", "..", "res", "resources_revision", "phase_step_x_fwd", "phase_step_y_fwd", "e2ee", "quake"};
        int known = 0;
        for (unsigned i = 0; i < sizeof ok / sizeof *ok; i++) known |= !strcmp(ok[i], info.name);
        if (!known) { printf("FAIL: unknown /%s\n", info.name); bad = 1; }
    }
    lfs_dir_close(&lfs, &d);
    int q = lfs_stat(&lfs, "/quake/cache.bin", &info) == 0;
    printf("%s: official files unchanged, /quake/cache.bin %s (%u B), %d of 1981 blocks used\n", bad ? "FAIL" : "OK",
           q ? "present" : "absent", q ? (unsigned) info.size : 0, (int) lfs_fs_size(&lfs));
    lfs_unmount(&lfs);
    return bad;
}
