/*
 prusa_quake: level data cache in one file, /quake/cache.bin, of the official firmware's
 littlefs on the xBuddy's external flash (XFLASH.md option (a)). -xflash builds and the PC
 test only. Uses plat_xf_* (port/xbuddy/xflash.c: the only xFLASH writer).
 */
#pragma once
#include <stdint.h>

#define XCACHE_SCRATCH 4096   // bytes of the caller's scratch buffer (lfs state while in use)

typedef struct {
    int on;               // usable
    int failed;           // an lfs error after we wrote: off for good (see xcache_fail)
    uint32_t max;         // bytes the file may have (free-space rule)
    uint32_t file_len;    // current level's data
    uint32_t level_max;   // per level (block map size)
    const uint16_t *map;  // data block numbers of the file (in the internal flash cache)
    uint32_t nmap;
    uint32_t reused, written, read_calls, read_bytes;
    int err;
    char msg[80];
} xcache_t;
extern xcache_t xcache;

// Checks (IDs, mount, geometry, /resources_revision, free space); never formats, never
// writes. 0: on.
int xcache_init(void *scratch);
// Level data: the n ranges (pak offset, length) in file order, read from the stick by
// read(); reuses the file if it holds exactly this (key + checksum), else rewrites it.
// store() keeps the block map (internal flash). 0: ok, -1: off (ranges stay on the stick).
typedef void (*xcache_read_fn)(uint32_t off, void *dst, uint32_t len);
typedef const void *(*xcache_store_fn)(const void *src, uint32_t len);
int xcache_commit(void *scratch, const uint32_t *off_len, int n, uint32_t key, xcache_read_fn read,
                  xcache_store_fn store);
// While playing: file bytes [foff, foff + len) straight from the chip.
void xcache_read(uint32_t foff, void *dst, uint32_t len);
// Removes /quake (the user's "delete flash cache" / clean exit). 0: done or nothing there.
int xcache_delete(void *scratch);
