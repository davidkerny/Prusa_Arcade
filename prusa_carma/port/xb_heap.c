/*
 * The heap of the game's printer image (port/xb_plat.h; mem_track.c on the PC test and in make
 * emu): where each block of loading goes is decided by the placement profile of the PC test
 * (tools/emu/make_profile.py, --alloc-profile), as in the emulated build:
 *
 *   'R' the printer's SRAM: placed one after another from __heap_start, without a header (they
 *       stay for the race; freeing one in the race keeps its memory);
 *   'O' the flash data region right after the image's code and constants (__fd_arena_start),
 *       without a header: read-only once the race runs;
 *   'T' the emulator's own memory (0x30000000): freed again while loading, never on the printer.
 *
 * From carma_heap_race_start() (the race is loaded, the snapshot point) every allocation is the
 * race's: first fit in what is left of SRAM above the 'R' blocks, 8-byte headers, neighbours
 * joined when freed. A few dozen live blocks at most (the renderer's scratch, gibs, skid models),
 * so walking them is cheap.
 */
#include "xb_plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t __fd_arena_start[], __fd_arena_limit[]; /* tools/printer/printer.ld */
extern uint8_t __heap_start[], __heap_end[];
#define TEMP_BASE 0x30000000u
#define TEMP_END 0x34000000u

size_t carma_heap_limit;
unsigned carma_alloc_failures;
int carma_alloc_log;
const char* carma_alloc_profile;

static uint8_t* profile; /* the builder's (newlib's heap, outside the printer's memory) */
static uint32_t profile_n, alloc_seq;
static uintptr_t fd_next = (uintptr_t)__fd_arena_start;
static uintptr_t temp_next = TEMP_BASE;
static uintptr_t ram_next = (uintptr_t)__heap_start;
static uint32_t in_use, peak_use, race_use, race_peak;
static uint8_t racing;

/* the race heap: blocks one after another from race_base to __heap_end */
typedef struct {
    uint32_t size; /* payload bytes, bit 0: in use */
    uint32_t pad;  /* keeps the payload 8-byte aligned */
} race_hdr_t;
static uintptr_t race_base;

static void profile_load(void) {
    FILE* f = fopen(carma_alloc_profile, "rb");
    long n;
    carma_alloc_profile = NULL;
    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        printf("alloc profile: cannot read it\n");
        abort();
    }
    profile = malloc((size_t)n);
    if (profile == NULL || fread(profile, 1, (size_t)n, f) != (size_t)n) {
        abort();
    }
    fclose(f);
    profile_n = (uint32_t)n;
    printf("alloc profile: %u allocations placed\n", (unsigned)profile_n);
}

static void* bump(size_t bytes, uintptr_t* next, uintptr_t end) {
    uintptr_t p = (*next + 3) & ~(uintptr_t)3; /* Dethrace claims 4-byte alignment (drmem.c) */
    if (p + bytes > end) {
        return NULL;
    }
    *next = p + bytes;
    return (void*)p;
}

void carma_heap_race_start(void) {
    race_hdr_t* h;
    if (racing) {
        return;
    }
    racing = 1;
    race_base = (ram_next + 7) & ~(uintptr_t)7;
    h = (race_hdr_t*)race_base;
    h->size = ((uint32_t)((uintptr_t)__heap_end - race_base) - sizeof(race_hdr_t)) & ~7u;
    h->pad = 0;
}

static void* race_alloc(size_t size) {
    uint32_t need = ((uint32_t)size + 7) & ~7u;
    uintptr_t at = race_base;
    if (need == 0) {
        need = 8;
    }
    while (at + sizeof(race_hdr_t) <= (uintptr_t)__heap_end) {
        race_hdr_t* h = (race_hdr_t*)at;
        uint32_t s = h->size & ~1u;
        if (!(h->size & 1u) && s >= need) {
            if (s >= need + sizeof(race_hdr_t) + 8) {
                race_hdr_t* rest = (race_hdr_t*)(at + sizeof(race_hdr_t) + need);
                rest->size = s - need - sizeof(race_hdr_t);
                rest->pad = 0;
                h->size = need;
                s = need;
            }
            h->size |= 1u;
            race_use += s;
            if (race_use > race_peak) {
                race_peak = race_use;
            }
            return h + 1;
        }
        at += sizeof(race_hdr_t) + s;
    }
    return NULL;
}

static void race_free(void* p) {
    race_hdr_t* h = (race_hdr_t*)p - 1;
    uintptr_t at;
    if (!(h->size & 1u)) {
        carma_alloc_failures++; /* freed twice: leave it */
        return;
    }
    h->size &= ~1u;
    race_use -= h->size;
    /* join free neighbours, front to back */
    at = race_base;
    while (at + sizeof(race_hdr_t) <= (uintptr_t)__heap_end) {
        race_hdr_t* a = (race_hdr_t*)at;
        uintptr_t next = at + sizeof(race_hdr_t) + (a->size & ~1u);
        race_hdr_t* b = (race_hdr_t*)next;
        if (next + sizeof(race_hdr_t) > (uintptr_t)__heap_end) {
            break;
        }
        if (!(a->size & 1u) && !(b->size & 1u)) {
            a->size += sizeof(race_hdr_t) + b->size;
            continue;
        }
        at = next;
    }
}

void* carma_alloc(size_t size, unsigned type) {
    void* p = NULL;
    char where = 'R';
    (void)type;
    alloc_seq++;
    if (racing) {
        p = race_alloc(size);
    } else {
        if (carma_alloc_profile != NULL) {
            profile_load();
        }
        if (profile != NULL && alloc_seq <= profile_n) {
            where = (char)profile[alloc_seq - 1];
        }
        if (where == 'O') {
            p = bump(size, &fd_next, (uintptr_t)__fd_arena_limit);
        } else if (where == 'T') {
            p = bump(size, &temp_next, TEMP_END);
        } else {
            p = bump(size, &ram_next, (uintptr_t)__heap_end);
        }
    }
    if (p == NULL) {
        carma_alloc_failures++;
        if (carma_builder_flag) {
            printf("mem FAIL %c %u B at allocation %u\n", where, (unsigned)size, (unsigned)alloc_seq);
        }
        return NULL;
    }
    in_use += (uint32_t)size;
    if (in_use > peak_use) {
        peak_use = in_use;
    }
    return p;
}

void carma_free(void* p) {
    uintptr_t a = (uintptr_t)p;
    if (p == NULL || !racing || a < race_base || a >= (uintptr_t)__heap_end) {
        return; /* loading's blocks (and the race's 'R' and 'O' ones) are never given back */
    }
    race_free(p);
}

int carma_mem_is_race(const void* p) {
    return racing && (uintptr_t)p >= race_base && (uintptr_t)p < (uintptr_t)__heap_end;
}

int carma_mem_is_readonly(const void* p) {
    /* the printer's flash (and the builder's image of it) */
    return (uintptr_t)p >= 0x08000000u && (uintptr_t)p < 0x08200000u;
}

size_t carma_mem_current(void) {
    return in_use;
}

size_t carma_mem_peak(void) {
    return peak_use;
}

void carma_mem_reset_peak(void) {
    peak_use = in_use;
}

void carma_alloc_arenas(uint32_t* ro_used, uint32_t* temp_used) {
    *ro_used = (uint32_t)(fd_next - (uintptr_t)__fd_arena_start);
    *temp_used = (uint32_t)(temp_next - TEMP_BASE);
}

uint32_t carma_heap_race_used(void) {
    return race_use;
}

/* the race's blocks end here: tools/printer/build_image.py saves the RAM up to it */
uint32_t carma_heap_ram_used(void) {
    return (uint32_t)(ram_next - (uintptr_t)__heap_start);
}

void carma_mem_report(const char* tag) {
    printf("mem %s: loading's blocks: RAM %u B of %u, flash data %u B, emulator-only %u B; the race's own %u B "
           "(peak %u) of %u; failures %u\n",
        tag, (unsigned)carma_heap_ram_used(), (unsigned)(__heap_end - __heap_start),
        (unsigned)(fd_next - (uintptr_t)__fd_arena_start), (unsigned)(temp_next - TEMP_BASE),
        (unsigned)race_use, (unsigned)race_peak,
        racing ? (unsigned)((uintptr_t)__heap_end - race_base) : 0u, carma_alloc_failures);
    fflush(stdout);
}

__attribute__((noinline)) void carma_snapshot_point(void) {
    __asm volatile("" ::: "memory"); /* the emulator stops at the entry of this function */
}
