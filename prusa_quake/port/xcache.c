/*
 prusa_quake: level data cache in /quake/cache.bin on the official littlefs (XFLASH.md (a)).

 Rules (SAFETY.md):
 - lfs v2.8.0, the official firmware's config exactly (read/prog 1, block 4096, 1981 blocks
   from chip 0x43000, block_cycles 500, cache 512, lookahead 16, name/file/attr max 0,
   metadata_max 4096). Never lfs_format: any mount error = cache off, nothing written.
 - Before any write: W25Q64 IDs, mount, lfs_fs_stat (disk 2.1, 4096 x 1981, name_max 255),
   /resources_revision present, free space: file <= 1981 blocks - non-/res, non-/quake
   files - 3.5 MiB (XFLASH.md 6(a): room for any official firmware to reinstall /res), and
   <= what is free now - 256 KB, and <= 3 MiB; below 1.5 MiB possible: off.
 - Only /quake and /quake/cache.bin are created, written, removed; nothing else is opened
   for writing.
 - An lfs error after we wrote: off for good, and /resources_revision is removed (XFLASH.md
   6(a): the official firmware then reinstalls /res from its .bbf on the USB stick, with a
   hash check).
 - While playing, reads go straight to the chip through a block map (no lfs, no writes).
 Copyright (C) 2026 prusa_quake. GPL v3.
 */
#include "xcache.h"
#include "plat.h"
#include "lfs.h"
#include <string.h>
#include <stdio.h>

#define FS_BASE 0x43000u
#define BLK 4096u
#define NBLK 1981u
#define KEEP_FREE (3584u * 1024u)   // 3.5 MiB
#define MAX_FILE (3u * 1024u * 1024u)
#define MIN_FILE (1536u * 1024u)
#define MARGIN (256u * 1024u)        // the fs is never filled beyond this
#define MAP_MAX 256                  // blocks per level: ~1 MiB
#define QDIR "/quake"
#define QFILE "/quake/cache.bin"
#define MAGIC 0x31435851u           // "QXC1"

int lfsg_block_of(lfs_t *lfs, lfs_file_t *file, uint32_t pos, uint32_t *block, uint32_t *off);

#ifdef __arm__
__attribute__((section(".ccm.xcache")))   // CPU only; set by xcache_init (NOLOAD)
#endif
xcache_t xcache;

typedef struct {
    lfs_t lfs;
    lfs_file_t f;
    struct lfs_config cfg;
    struct lfs_file_config fcfg;
    uint32_t look[4];
    uint8_t rbuf[512], pbuf[512], fbuf[512], chunk[512];
    uint16_t map[MAP_MAX];
} scratch_t;
_Static_assert(sizeof(scratch_t) <= XCACHE_SCRATCH, "xcache scratch");

typedef struct { uint32_t magic, key, data_len, data_sum, sum; } trailer_t;

static int bd_read(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, void *buf, lfs_size_t n)
{
    (void) c;
    return b < NBLK && o + n <= BLK && !plat_xf_read(FS_BASE + b * BLK + o, buf, n) ? 0 : LFS_ERR_IO;
}
static int bd_prog(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, const void *buf, lfs_size_t n)
{
    (void) c;
    xcache.written += n;
    return b < NBLK && o + n <= BLK && !plat_xf_program(FS_BASE + b * BLK + o, buf, n) ? 0 : LFS_ERR_IO;
}
static int bd_erase(const struct lfs_config *c, lfs_block_t b)
{
    (void) c;
    return b < NBLK && !plat_xf_erase4k(FS_BASE + b * BLK) ? 0 : LFS_ERR_IO;
}
static int bd_sync(const struct lfs_config *c)
{
    (void) c;
    return 0;
}

static uint32_t sum32(const void *p, unsigned n, uint32_t h)
{
    const uint8_t *b = p;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}

static void say(const char *s, int err)
{
    snprintf(xcache.msg, sizeof xcache.msg, err ? "xFLASH cache off: %s (%d)" : "xFLASH cache: %s", s, err);
}

static int mount(scratch_t *S)
{
    memset(S, 0, sizeof *S);
    S->cfg = (struct lfs_config) {
        .read = bd_read, .prog = bd_prog, .erase = bd_erase, .sync = bd_sync,
        .read_size = 1, .prog_size = 1, .block_size = BLK, .block_count = NBLK,
        .block_cycles = 500, .cache_size = 512, .lookahead_size = 16,
        .read_buffer = S->rbuf, .prog_buffer = S->pbuf, .lookahead_buffer = S->look,
        .name_max = 0, .file_max = 0, .attr_max = 0, .metadata_max = 4096,
    };
    S->fcfg.buffer = S->fbuf;
    return lfs_mount(&S->lfs, &S->cfg);   // never lfs_format (SAFETY.md)
}

// Blocks a file or tree takes (estimate: CTZ data blocks; inline files 0; a dir 2).
static uint32_t du(lfs_t *lfs, char *path, int depth)
{
    struct lfs_info info;
    if (lfs_stat(lfs, path, &info) < 0)
        return 0;
    if (info.type == LFS_TYPE_REG)
        return info.size <= 512 ? 0 : (info.size + BLK - 9) / (BLK - 8);
    uint32_t n = 2;
    lfs_dir_t dir;
    if (depth > 4 || lfs_dir_open(lfs, &dir, path) < 0)
        return n;
    const size_t len = strlen(path);
    while (lfs_dir_read(lfs, &dir, &info) > 0)
    {
        if (!strcmp(info.name, ".") || !strcmp(info.name, "..") || len + strlen(info.name) + 2 > 128)
            continue;
        snprintf(path + len, 128 - len, "/%s", info.name);
        n += du(lfs, path, depth + 1);
        path[len] = 0;
    }
    lfs_dir_close(lfs, &dir);
    return n;
}

#ifdef XB_HOST
#include <stdlib.h>
static int getenv_norev(void) { return getenv("QHOST_NOREVRM") != 0; }
#else
static int getenv_norev(void) { return 0; }
#endif
// An lfs error after we wrote: stop for good; let the official firmware reinstall /res.
static int fail(scratch_t *S, const char *what, int err)
{
    xcache.on = 0;
    xcache.failed = 1;
    xcache.err = err;
    // no more lfs calls on this mount (a close or commit after an error could write from a
    // stale RAM state); a fresh mount sees what is on the chip, as after a power cut
    int r = getenv_norev() ? -99 : mount(S);
    if (!r)
    {
        r = lfs_remove(&S->lfs, "/resources_revision");
        lfs_unmount(&S->lfs);
    }
    snprintf(xcache.msg, sizeof xcache.msg, "xFLASH error %d (%s): cache off; revision %s", err, what,
             r ? "NOT removed" : "removed");
    plat_xcache_error(xcache.msg);
    return -1;
}

int xcache_init(void *scratch)
{
    scratch_t *S = scratch;
    uint8_t a[2], b[3];
    memset(&xcache, 0, sizeof xcache);
    if (plat_xf_ids(a, b))
    {
        snprintf(xcache.msg, sizeof xcache.msg, "xFLASH cache off: chip %02X %02X / %02X %02X %02X is not a W25Q64",
                 a[0], a[1], b[0], b[1], b[2]);
        return -1;
    }
    int err = mount(S);
    if (err)
        return say("littlefs does not mount (left alone, not formatted)", err), -1;
    struct lfs_fsinfo fi;
    err = lfs_fs_stat(&S->lfs, &fi);
    if (err || fi.disk_version != 0x00020001u || fi.block_size != BLK || fi.block_count != NBLK || fi.name_max != 255)
    {
        lfs_unmount(&S->lfs);
        return say("littlefs version/geometry differs", err ? err : -1), -1;
    }
    struct lfs_info info;
    if (lfs_stat(&S->lfs, "/resources_revision", &info) < 0)
    {
        lfs_unmount(&S->lfs);
        return say("no /resources_revision (not the official file system?)", -2), -1;
    }
    const lfs_ssize_t used = lfs_fs_size(&S->lfs);
    char path[128] = "/res";
    const uint32_t res = du(&S->lfs, path, 0);
    strcpy(path, QDIR);
    const uint32_t ours = du(&S->lfs, path, 0);
    lfs_unmount(&S->lfs);
    if (used < 0)
        return say("lfs_fs_size", (int) used), -1;
    const int64_t others = (int64_t) used - res - ours;   // not /res, not ours: must stay
    int64_t room = ((int64_t) NBLK - (others > 0 ? others : 0)) * BLK - KEEP_FREE;
    const int64_t free_now = ((int64_t) NBLK - used + ours) * BLK - MARGIN;   // never fill the fs
    if (free_now < room)
        room = free_now;
    xcache.max = room > MAX_FILE ? MAX_FILE : room > 0 ? (uint32_t) room : 0;
    xcache.level_max = MAP_MAX * (BLK - 8) - 2 * BLK;
    if (xcache.level_max > xcache.max - sizeof(trailer_t))
        xcache.level_max = xcache.max - sizeof(trailer_t);
    if (xcache.max < MIN_FILE)
    {
        snprintf(xcache.msg, sizeof xcache.msg, "xFLASH cache off: only %u KB possible (fs %u blocks used, /res %u)",
                 (unsigned) (xcache.max >> 10), (unsigned) used, (unsigned) res);
        xcache.max = 0;
        return -1;
    }
    snprintf(xcache.msg, sizeof xcache.msg, "xFLASH cache on: up to %u KB (fs: %u of %u blocks used, /res %u)",
             (unsigned) (xcache.max >> 10), (unsigned) used, NBLK, (unsigned) res);
    xcache.on = 1;
    return 0;
}

static int build_map(scratch_t *S, uint32_t size, xcache_store_fn store)
{
    uint32_t n = 0;
    for (uint32_t pos = 0; pos < size; n++)
    {
        uint32_t blk, off;
        int err = lfsg_block_of(&S->lfs, &S->f, pos, &blk, &off);
        if (err || n == MAP_MAX || blk >= NBLK || off >= BLK)
            return err ? err : LFS_ERR_CORRUPT;
        S->map[n] = (uint16_t) blk;
        pos += BLK - off;
    }
    xcache.map = store(S->map, n * 2);
    xcache.nmap = n;
    return xcache.map ? 0 : LFS_ERR_NOSPC;
}

int xcache_commit(void *scratch, const uint32_t *ol, int n, uint32_t key, xcache_read_fn read, xcache_store_fn store)
{
    scratch_t *S = scratch;
    if (!xcache.on)
        return -1;
    xcache.map = 0;
    xcache.nmap = 0;
    uint32_t len = 0;
    for (int i = 0; i < n; i++)
        len += ol[2 * i + 1];
    if (len > xcache.level_max)
        return -1;
    key = sum32(&len, 4, key);
    if (mount(S))
    {
        xcache.on = 0;
        return say("littlefs does not mount any more", -1), -1;
    }
    trailer_t t;
    int err;
    // the file of last time, if it is exactly this level's data
    if (lfs_file_opencfg(&S->lfs, &S->f, QFILE, LFS_O_RDONLY, &S->fcfg) == 0)
    {
        int same = lfs_file_size(&S->lfs, &S->f) == (lfs_soff_t) (len + sizeof t) &&
                   lfs_file_seek(&S->lfs, &S->f, len, LFS_SEEK_SET) == (lfs_soff_t) len &&
                   lfs_file_read(&S->lfs, &S->f, &t, sizeof t) == sizeof t && t.magic == MAGIC && t.key == key &&
                   t.data_len == len && t.sum == sum32(&t, 16, 2166136261u);
        if (same)
        {
            uint32_t s = 2166136261u;
            lfs_file_rewind(&S->lfs, &S->f);
            for (uint32_t done = 0; same && done < len; done += sizeof S->chunk)
            {
                const uint32_t k = len - done < sizeof S->chunk ? len - done : sizeof S->chunk;
                same = lfs_file_read(&S->lfs, &S->f, S->chunk, k) == (lfs_ssize_t) k;
                s = sum32(S->chunk, k, s);
            }
            same = same && s == t.data_sum;
        }
        if (same && !build_map(S, len, store))
        {
            lfs_file_close(&S->lfs, &S->f);
            lfs_unmount(&S->lfs);
            xcache.file_len = len;
            xcache.reused++;
            say("level data reused", 0);
            return 0;
        }
        lfs_file_close(&S->lfs, &S->f);
    }
    // write it: old file away first (room), then data, trailer last
    plat_step("xFLASH: writing level data KB", len >> 10);
    err = lfs_remove(&S->lfs, QFILE);
    if (err && err != LFS_ERR_NOENT)
        return fail(S, "remove", err);
    err = lfs_mkdir(&S->lfs, QDIR);
    if (err && err != LFS_ERR_EXIST)
        return fail(S, "mkdir", err);
    err = lfs_file_opencfg(&S->lfs, &S->f, QFILE, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC, &S->fcfg);
    if (err)
        return fail(S, "create", err);
    uint32_t s = 2166136261u, done = 0;
    for (int i = 0; i < n; i++)
        for (uint32_t o = 0; o < ol[2 * i + 1]; o += sizeof S->chunk)
        {
            const uint32_t k = ol[2 * i + 1] - o < sizeof S->chunk ? ol[2 * i + 1] - o : sizeof S->chunk;
            read(ol[2 * i] + o, S->chunk, k);
            s = sum32(S->chunk, k, s);
            lfs_ssize_t w = lfs_file_write(&S->lfs, &S->f, S->chunk, k);
            if (w != (lfs_ssize_t) k)
                return fail(S, "write", w < 0 ? (int) w : LFS_ERR_IO);
            done += k;
            if (!(done & 0xFFFF))
                plat_step("xFLASH: writing level data KB", done >> 10);
        }
    t = (trailer_t) {MAGIC, key, len, s, 0};
    t.sum = sum32(&t, 16, 2166136261u);
    lfs_ssize_t w = lfs_file_write(&S->lfs, &S->f, &t, sizeof t);
    if (w != sizeof t)
        return fail(S, "write", w < 0 ? (int) w : LFS_ERR_IO);
    err = lfs_file_close(&S->lfs, &S->f);
    if (err)
        return fail(S, "close", err);
    err = lfs_file_opencfg(&S->lfs, &S->f, QFILE, LFS_O_RDONLY, &S->fcfg);
    if (err)
        return fail(S, "reopen", err);
    err = build_map(S, len, store);
    lfs_file_close(&S->lfs, &S->f);
    lfs_unmount(&S->lfs);
    if (err)
    {
        say("block map", err);
        return -1;   // nothing broken: the file is just not used
    }
    xcache.file_len = len;
    say("level data written", 0);
    return 0;
}

void xcache_read(uint32_t foff, void *dst, uint32_t len)
{
    uint8_t *d = dst;
    xcache.read_calls++;
    xcache.read_bytes += len;
    while (len)
    {
        // block index of a CTZ file position (lfs_ctz_index): blocks 1.. start with pointers
        uint32_t off = foff, i = off / (BLK - 8);
        if (i)
        {
            i = (off - 4 * (__builtin_popcount(i - 1) + 2)) / (BLK - 8);
            off = off - (BLK - 8) * i - 4 * __builtin_popcount(i);
        }
        uint32_t k = BLK - off < len ? BLK - off : len;
        if (i >= xcache.nmap || plat_xf_read(FS_BASE + xcache.map[i] * BLK + off, d, k))
            plat_fatal("xFLASH cache read outside the file");
        d += k;
        foff += k;
        len -= k;
    }
}

int xcache_delete(void *scratch)
{
    scratch_t *S = scratch;
    uint8_t a[2], b[3];
    if (plat_xf_ids(a, b) || mount(S))
        return -1;
    int e1 = lfs_remove(&S->lfs, QFILE), e2 = lfs_remove(&S->lfs, QDIR);
    lfs_unmount(&S->lfs);
    xcache.on = 0;
    return (e1 && e1 != LFS_ERR_NOENT) || (e2 && e2 != LFS_ERR_NOENT) ? -1 : 0;
}
