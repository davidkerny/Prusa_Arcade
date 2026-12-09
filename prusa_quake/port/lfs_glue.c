/*
 prusa_quake: littlefs v2.8.0 (third_party/littlefs, unmodified copy of the official 8.0.3
 firmware's lib/Middlewares/Third_Party/littlefs) compiled here, plus one helper that needs
 its internals: where a file's data block of a given position is (lfs_ctz_find), so that
 the game reads its cache file straight from the chip while playing (no lfs on that path).
 Copyright (C) 2026 prusa_quake. GPL v3 (littlefs: BSD-3, third_party/littlefs/LICENSE.md).
 */
#include "lfs.c"

int lfsg_block_of(lfs_t *lfs, lfs_file_t *file, uint32_t pos, uint32_t *block, uint32_t *off)
{
    lfs_block_t b;
    lfs_off_t o;
    int err = lfs_ctz_find(lfs, NULL, &file->cache, file->ctz.head, file->ctz.size, pos, &b, &o);
    *block = b;
    *off = o;
    return err;
}
