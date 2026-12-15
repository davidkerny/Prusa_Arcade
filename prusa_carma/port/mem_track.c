/*
 * Heap accounting for every engine allocation (see carma_port.h).
 *
 * Each block carries an 8-byte header (payload size, memory class). Counted: the payload
 * per class, now and at its peak, and every class at the moment of the total's peak (the
 * number that has to fit in the printer's RAM). The header and the C library's own block
 * overhead are not in the payload numbers; "allocs" tells how many blocks they cost.
 * Per-class statistics (5 KB of tables) only with CARMA_MEM_CLASSES (the PC builds); the
 * printer keeps the totals.
 */
#include "carma_port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCLASS 256
#define MAGIC 0xCA7Au

typedef struct {
    uint32_t size;
    uint16_t type;
    uint16_t magic;
} hdr_t;

size_t carma_heap_limit;
unsigned carma_alloc_failures;

#ifdef CARMA_MEM_CLASSES
static size_t cur[NCLASS], peak[NCLASS], at_peak[NCLASS];
static unsigned live[NCLASS], total_n[NCLASS];
#endif
static size_t total_cur, total_peak;
static unsigned total_live, total_live_peak;

extern char* gMem_names[]; /* engine/dethrace/DETHRACE/common/drmem.c */

#ifdef CARMA_MEM_CLASSES
static const char* class_name(unsigned type) {
    if (type == 0) {
        return "malloc";
    }
    if (type < 247 && gMem_names[type] != NULL && gMem_names[type][0] != '\0') {
        return gMem_names[type];
    }
    return "?";
}
#else
static const char* class_name(unsigned type) {
    (void)type;
    return "";
}
#endif

void* carma_alloc(size_t size, unsigned type) {
    hdr_t* h;

    type &= NCLASS - 1;
    if (carma_heap_limit != 0 && total_cur + size > carma_heap_limit) {
        carma_alloc_failures++;
        printf("mem FAIL %s %u B (in use %u, limit %u)\n", class_name(type), (unsigned)size,
            (unsigned)total_cur, (unsigned)carma_heap_limit);
        return NULL;
    }
    h = malloc(sizeof(hdr_t) + size);
    if (h == NULL) {
        carma_alloc_failures++;
        return NULL;
    }
    h->size = (uint32_t)size;
    h->type = (uint16_t)type;
    h->magic = MAGIC;

#ifdef CARMA_MEM_CLASSES
    cur[type] += size;
    live[type]++;
    total_n[type]++;
    if (cur[type] > peak[type]) {
        peak[type] = cur[type];
    }
#endif
    total_cur += size;
    total_live++;
    if (total_live > total_live_peak) {
        total_live_peak = total_live;
    }
    if (total_cur > total_peak) {
        total_peak = total_cur;
#ifdef CARMA_MEM_CLASSES
        memcpy(at_peak, cur, sizeof(cur));
#endif
    }
    return h + 1;
}

void carma_free(void* p) {
    hdr_t* h;

    if (p == NULL) {
        return;
    }
    h = (hdr_t*)p - 1;
    if (h->magic != MAGIC) {
        printf("mem FREE of a block not from carma_alloc: %p\n", p);
        abort();
    }
    h->magic = 0;
#ifdef CARMA_MEM_CLASSES
    cur[h->type] -= h->size;
    live[h->type]--;
#endif
    total_cur -= h->size;
    total_live--;
    free(h);
}

size_t carma_mem_current(void) {
    return total_cur;
}

size_t carma_mem_peak(void) {
    return total_peak;
}

void carma_mem_reset_peak(void) {
    total_peak = total_cur;
#ifdef CARMA_MEM_CLASSES
    memcpy(at_peak, cur, sizeof(cur));
    memcpy(peak, cur, sizeof(cur));
#endif
    total_live_peak = total_live;
}

void carma_mem_report(const char* tag) {
#ifdef CARMA_MEM_CLASSES
    unsigned i;
#endif

    printf("mem %s: in use %u B in %u blocks, peak %u B (%u blocks max), failures %u\n", tag,
        (unsigned)total_cur, total_live, (unsigned)total_peak, total_live_peak, carma_alloc_failures);
#ifdef CARMA_MEM_CLASSES
    for (i = 0; i < NCLASS; i++) {
        if (peak[i] == 0 && cur[i] == 0) {
            continue;
        }
        printf("mem %s:   %-28s now %8u (%5u blocks) at-peak %8u  own-peak %8u  allocs %6u\n", tag,
            class_name(i), (unsigned)cur[i], live[i], (unsigned)at_peak[i], (unsigned)peak[i], total_n[i]);
    }
#endif
    fflush(stdout);
}
