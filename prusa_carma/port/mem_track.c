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
#ifdef CARMA_WRITE_TRACK
#define _GNU_SOURCE /* REG_EIP */
#endif
#include "carma_port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCLASS 256
#define MAGIC 0xCA7Au
#define MAGIC_WT 0xCA7Bu /* a block of the write tracker (own pages) */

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

#ifdef CARMA_WRITE_TRACK
static hdr_t* wt_alloc(size_t size, unsigned type);
static void wt_free(hdr_t* h);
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
#ifdef CARMA_WRITE_TRACK
    h = carma_write_track ? wt_alloc(size, type) : malloc(sizeof(hdr_t) + size);
#else
    h = malloc(sizeof(hdr_t) + size);
#endif
    if (h == NULL) {
        carma_alloc_failures++;
        return NULL;
    }
    h->size = (uint32_t)size;
    h->type = (uint16_t)type;
#ifdef CARMA_WRITE_TRACK
    h->magic = carma_write_track ? MAGIC_WT : MAGIC;
#else
    h->magic = MAGIC;
#endif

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
#ifdef CARMA_WRITE_TRACK
    if (h->magic == MAGIC_WT) {
#ifdef CARMA_MEM_CLASSES
        cur[h->type] -= h->size;
        live[h->type]--;
#endif
        total_cur -= h->size;
        total_live--;
        wt_free(h); /* no write to the header: it may be frozen */
        return;
    }
#endif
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

#ifndef CARMA_WRITE_TRACK
int carma_mem_is_readonly(const void* p) {
    (void)p;
    return 0;
}
#endif

#ifdef CARMA_WRITE_TRACK
/* ---- write tracking (PC test, 32-bit; carma_port.h) ---------------------------------------
 * Each block is its own mapping (header + payload, whole pages); a table with one entry per
 * page of the 32-bit address space (4 MB) names the block a page belongs to, so the SIGSEGV
 * handler finds it in O(1). Freezing makes every live block PROT_READ; the first write to a
 * page faults, is counted and unprotects that page only, so the block's written pages are
 * counted too. Writers: the faulting instruction if it is in the executable, otherwise
 * (memcpy, memset, ...) the first caller in the executable. Addresses are printed as
 * offsets from __executable_start (addr2line -e <binary>). */
#include <execinfo.h>
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

#if UINTPTR_MAX != 0xffffffffu
#error "CARMA_WRITE_TRACK needs a 32-bit build (one table entry per page of the address space)"
#endif

#define WT_PAGE 4096u
#define WT_BT 8
#define WT_WRITERS 512

typedef struct {
    char* map;
    uint32_t npages, size;
    uint16_t type;
    uint8_t used, frozen;
    uint32_t written_pages, first_write;
    uint32_t seq; /* allocation number (carma_alloc calls with tracking on, from 1) */
    uint8_t ram;  /* enforcing: the profile says written, not frozen */
    uintptr_t writer;
    uintptr_t site[WT_BT];
    uintptr_t chain[WT_BT]; /* the first writer's callers */
} wt_block_t;

typedef struct {
    uintptr_t addr;
    uint32_t pages, blocks;
} wt_writer_t;

int carma_write_track;
const char* carma_write_enforce; /* a profile: the seq numbers of blocks a race writes */
static uint32_t wt_seq;
static unsigned wt_ram_blocks;
static size_t wt_ram_bytes;
extern char __executable_start[], etext[];
/* the PC test counts frames (plat_host.c); the render tests link this file without it */
unsigned carma_frame_count __attribute__((weak));

static wt_block_t* wt_blocks;
static uint32_t wt_nblocks, wt_cap, wt_free_list = 0xffffffffu;
static uint32_t* wt_owner; /* page number -> block index + 1 */
static int wt_frozen;
static unsigned wt_freeze_frame;
static wt_writer_t wt_writers[WT_WRITERS];
static unsigned wt_nwriters, wt_writer_overflow;
static uint32_t wt_pages_written;
/* since the freeze: blocks allocated, frozen blocks freed (bytes, count) */
static size_t wt_new_bytes, wt_freed_bytes;
static unsigned wt_new_n, wt_freed_n;
#ifdef CARMA_MEM_CLASSES
static size_t wt_new_cls[NCLASS], wt_freed_cls[NCLASS];
#endif

static int wt_in_exe(uintptr_t a) {
    return a >= (uintptr_t)__executable_start && a < (uintptr_t)etext;
}

static uintptr_t wt_off(uintptr_t a) {
    return a - (uintptr_t)__executable_start;
}

static hdr_t* wt_alloc(size_t size, unsigned type) {
    size_t bytes = (sizeof(hdr_t) + size + WT_PAGE - 1) & ~(size_t)(WT_PAGE - 1);
    char* map;
    uint32_t i, idx, first;
    wt_block_t* b;
    void* bt[WT_BT + 2];
    int n;

    if (wt_owner == NULL) {
        wt_owner = calloc((size_t)1 << 20, sizeof(uint32_t));
        if (wt_owner == NULL) {
            return NULL;
        }
    }
    map = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (map == MAP_FAILED) {
        return NULL;
    }
    if (wt_free_list != 0xffffffffu) {
        idx = wt_free_list;
        wt_free_list = wt_blocks[idx].first_write; /* the free list reuses this field */
    } else {
        if (wt_nblocks == wt_cap) {
            wt_cap = wt_cap ? wt_cap * 2 : 16384;
            wt_blocks = realloc(wt_blocks, wt_cap * sizeof(wt_block_t));
            if (wt_blocks == NULL) {
                abort();
            }
        }
        idx = wt_nblocks++;
    }
    b = &wt_blocks[idx];
    memset(b, 0, sizeof(*b));
    b->map = map;
    b->npages = (uint32_t)(bytes / WT_PAGE);
    b->size = (uint32_t)size;
    b->type = (uint16_t)type;
    b->used = 1;
    b->seq = ++wt_seq;
    /* the caller chain: frame 0 is wt_alloc, 1 carma_alloc */
    n = backtrace(bt, WT_BT + 2);
    for (i = 2; i < (uint32_t)n && i - 2 < WT_BT; i++) {
        b->site[i - 2] = wt_in_exe((uintptr_t)bt[i]) ? wt_off((uintptr_t)bt[i]) : 0;
    }
    first = (uint32_t)((uintptr_t)map / WT_PAGE);
    for (i = 0; i < b->npages; i++) {
        wt_owner[first + i] = idx + 1;
    }
    if (wt_frozen) {
        wt_new_bytes += size;
        wt_new_n++;
#ifdef CARMA_MEM_CLASSES
        wt_new_cls[type & (NCLASS - 1)] += size;
#endif
    }
    return (hdr_t*)map;
}

static void wt_free(hdr_t* h) {
    uint32_t first = (uint32_t)((uintptr_t)h / WT_PAGE);
    uint32_t idx = wt_owner[first], i;
    wt_block_t* b;

    if (idx == 0 || wt_blocks[idx - 1].map != (char*)h) {
        printf("mem FREE of an unknown tracked block: %p\n", (void*)(h + 1));
        abort();
    }
    b = &wt_blocks[idx - 1];
    if (b->frozen) {
        wt_freed_bytes += b->size;
        wt_freed_n++;
#ifdef CARMA_MEM_CLASSES
        wt_freed_cls[b->type & (NCLASS - 1)] += b->size;
#endif
    }
    for (i = 0; i < b->npages; i++) {
        wt_owner[first + i] = 0;
    }
    munmap(b->map, (size_t)b->npages * WT_PAGE);
    b->used = 0;
    b->first_write = wt_free_list;
    wt_free_list = idx - 1;
}

/* The writer (the faulting instruction if it is in the executable, else the first caller in
 * the executable) and, with chain != NULL, the callers after it. backtrace() from the handler:
 * its own frames (maybe in the sanitizer's library), the handler's frames (executable), the
 * signal trampoline (outside), the interrupted function (executable, or a library function
 * such as memcpy), its callers. */
static uintptr_t wt_writer_of(void* ctx, uintptr_t* chain) {
    ucontext_t* uc = ctx;
    uintptr_t ip = (uintptr_t)uc->uc_mcontext.gregs[REG_EIP];
    uintptr_t w = wt_in_exe(ip) ? wt_off(ip) : 0;
    void* bt[32];
    int n, i, k = 0, state = 0;

    if (w != 0 && chain == NULL) {
        return w;
    }
    n = backtrace(bt, 32);
    for (i = 0; i < n; i++) {
        uintptr_t a = (uintptr_t)bt[i];
        int in = wt_in_exe(a);
        if (state == 0 && in) {
            state = 1; /* the handler */
        } else if (state == 1 && !in) {
            state = 2; /* the trampoline */
        } else if (state == 2) {
            /* the interrupted function: the same as ip when that is in the executable */
            state = 3;
            if (in && w == 0) {
                w = wt_off(a);
            }
        } else if (state == 3 && in) {
            if (w == 0) {
                w = wt_off(a); /* the caller of a library function */
            } else if (chain != NULL && k < WT_BT) {
                chain[k++] = wt_off(a);
            }
        }
    }
    return w;
}

static void wt_segv(int sig, siginfo_t* si, void* ctx) {
    uintptr_t a = (uintptr_t)si->si_addr;
    uint32_t idx = wt_owner != NULL ? wt_owner[a / WT_PAGE] : 0;
    wt_block_t* b;
    uintptr_t w;
    unsigned i;

    if (idx == 0 || !wt_blocks[idx - 1].frozen) {
        static const char msg[] = "write tracking: a fault outside the frozen heap\n";
        ssize_t r = write(2, msg, sizeof(msg) - 1);
        (void)r;
        signal(sig, SIG_DFL); /* the instruction faults again: the usual crash */
        return;
    }
    b = &wt_blocks[idx - 1];
    mprotect((void*)(a & ~(uintptr_t)(WT_PAGE - 1)), WT_PAGE, PROT_READ | PROT_WRITE);
    if (b->written_pages++ == 0) {
        w = wt_writer_of(ctx, b->chain);
        b->first_write = carma_frame_count;
        b->writer = w;
    } else {
        w = wt_writer_of(ctx, NULL);
    }
    wt_pages_written++;
    for (i = 0; i < wt_nwriters && wt_writers[i].addr != w; i++) {
    }
    if (i == wt_nwriters) {
        if (wt_nwriters == WT_WRITERS) {
            wt_writer_overflow++;
            return;
        }
        wt_writers[wt_nwriters++].addr = w;
    }
    wt_writers[i].pages++;
    if (b->written_pages == 1) {
        wt_writers[i].blocks++;
    }
}

void carma_mem_freeze(void) {
    struct sigaction sa;
    uint32_t i, n = 0;
    size_t bytes = 0;

    uint8_t* keep = NULL;

    if (!carma_write_track || wt_frozen) {
        return;
    }
    if (carma_write_enforce != NULL) {
        /* one seq number per line; those blocks stay writable (RAM on the printer) */
        FILE* f = fopen(carma_write_enforce, "r");
        unsigned long q;
        if (f == NULL) {
            printf("write enforce: cannot open %s\n", carma_write_enforce);
            abort();
        }
        keep = calloc(wt_seq + 1, 1);
        while (fscanf(f, "%lu", &q) == 1) {
            if (q <= wt_seq) {
                keep[q] = 1;
            }
        }
        fclose(f);
    }
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = wt_segv;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    for (i = 0; i < wt_nblocks; i++) {
        wt_block_t* b = &wt_blocks[i];
        if (!b->used) {
            continue;
        }
        if (keep != NULL && keep[b->seq]) {
            b->ram = 1;
            wt_ram_blocks++;
            wt_ram_bytes += b->size;
            continue;
        }
        mprotect(b->map, (size_t)b->npages * WT_PAGE, PROT_READ);
        b->frozen = 1;
        n++;
        bytes += b->size;
    }
    free(keep);
    wt_frozen = 1;
    wt_freeze_frame = carma_frame_count;
    printf("write freeze at frame %u: %u blocks, %u B read-only from now", carma_frame_count, n,
        (unsigned)bytes);
    if (carma_write_enforce != NULL) {
        printf(" (profile %s: %u blocks, %u B stay writable)", carma_write_enforce, wt_ram_blocks,
            (unsigned)wt_ram_bytes);
    }
    printf("\n");
}

int carma_mem_is_readonly(const void* p) {
    uint32_t idx;
    if (!wt_frozen || wt_owner == NULL) {
        return 0;
    }
    idx = wt_owner[(uintptr_t)p / WT_PAGE];
    return idx != 0 && wt_blocks[idx - 1].frozen;
}

static uint32_t wt_written_bytes(const wt_block_t* b) {
    uint32_t w = b->written_pages * WT_PAGE;
    return w < b->size ? w : b->size;
}

void carma_mem_write_report(const char* tag, int blocks) {
    size_t fz = 0, wr = 0, wr_blocks = 0;
    unsigned nf = 0, nw = 0, i, j;
#ifdef CARMA_MEM_CLASSES
    static size_t cf[NCLASS], cw[NCLASS], cwb[NCLASS];
    static unsigned nf_c[NCLASS], nw_c[NCLASS];
    memset(cf, 0, sizeof(cf));
    memset(cw, 0, sizeof(cw));
    memset(cwb, 0, sizeof(cwb));
    memset(nf_c, 0, sizeof(nf_c));
    memset(nw_c, 0, sizeof(nw_c));
#endif

    if (!wt_frozen) {
        return;
    }
    for (i = 0; i < wt_nblocks; i++) {
        const wt_block_t* b = &wt_blocks[i];
        if (!b->used || !b->frozen) {
            continue;
        }
        fz += b->size;
        nf++;
#ifdef CARMA_MEM_CLASSES
        cf[b->type] += b->size;
        nf_c[b->type]++;
#endif
        if (b->written_pages != 0) {
            wr += wt_written_bytes(b);
            wr_blocks += b->size;
            nw++;
#ifdef CARMA_MEM_CLASSES
            cw[b->type] += wt_written_bytes(b);
            cwb[b->type] += b->size;
            nw_c[b->type]++;
#endif
        }
    }
    printf("write %s: frozen at frame %u: %u blocks, %u B still live; written since: %u blocks "
           "(%u B in them, %u B in the written pages); allocated since: %u blocks, %u B (%u B "
           "now in use in all); frozen blocks freed since: %u, %u B\n",
        tag, wt_freeze_frame, nf, (unsigned)fz, nw, (unsigned)wr_blocks, (unsigned)wr, wt_new_n,
        (unsigned)wt_new_bytes, (unsigned)total_cur, wt_freed_n, (unsigned)wt_freed_bytes);
#ifdef CARMA_MEM_CLASSES
    for (i = 0; i < NCLASS; i++) {
        if (cf[i] == 0 && wt_new_cls[i] == 0 && wt_freed_cls[i] == 0) {
            continue;
        }
        printf("write %s:   %-28s frozen %8u (%5u) written %8u (%5u blocks of %8u B) new %8u freed %8u\n",
            tag, class_name(i), (unsigned)cf[i], nf_c[i], (unsigned)cw[i], nw_c[i], (unsigned)cwb[i],
            (unsigned)wt_new_cls[i], (unsigned)wt_freed_cls[i]);
    }
#endif
    if (!blocks) {
        fflush(stdout);
        return;
    }
    for (i = 0; i < wt_nwriters; i++) {
        printf("wwriter %s 0x%x pages %u blocks %u\n", tag, (unsigned)wt_writers[i].addr,
            wt_writers[i].pages, wt_writers[i].blocks);
    }
    if (wt_writer_overflow != 0) {
        printf("wwriter %s overflow %u pages\n", tag, wt_writer_overflow);
    }
    /* wblk TAG SEQ CLASS SIZE PAGES WRITTEN_PAGES FIRST_WRITE_FRAME WRITER SITE x8 [CHAIN x8] */
    for (i = 0; i < wt_nblocks; i++) {
        const wt_block_t* b = &wt_blocks[i];
        if (!b->used || !b->frozen) {
            continue;
        }
        printf("wblk %s %u %s %u %u %u %u 0x%x", tag, b->seq, class_name(b->type), b->size, b->npages,
            b->written_pages, b->first_write, (unsigned)b->writer);
        for (j = 0; j < WT_BT; j++) {
            printf(" 0x%x", (unsigned)b->site[j]);
        }
        if (b->written_pages != 0) {
            for (j = 0; j < WT_BT; j++) {
                printf(" 0x%x", (unsigned)b->chain[j]);
            }
        }
        printf("\n");
    }
    fflush(stdout);
}
#endif
