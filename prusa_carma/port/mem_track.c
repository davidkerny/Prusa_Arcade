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
    uint32_t seq; /* allocation number, from 1 */
    uint32_t pad; /* keeps the payload 8-byte aligned */
} hdr_t;

size_t carma_heap_limit;
unsigned carma_alloc_failures;
int carma_alloc_log; /* "alloc SEQ CLASS SIZE" / "free SEQ" for every allocation (--alloc-log) */
static unsigned alloc_seq;

#ifdef CARMA_EMU
/* The snapshot builder (make emu, tools/emu/run.py): with a profile (--alloc-profile FILE, one
 * byte per allocation number, tools/emu/make_profile.py) each block goes where the race will
 * need it: 'R' the printer's RAM (newlib's malloc), 'O' the flash data region (never written
 * once the race runs: read-only after a restore), 'T' a region only the emulator has (freed
 * again while loading). Without a profile, or past its end: malloc. HANDOFF.md, phase C. */
#define EMU_RO_BASE 0x08400000u
#define EMU_RO_END 0x08B00000u
#define EMU_TEMP_BASE 0x30000000u
#define EMU_TEMP_END 0x34000000u
const char* carma_alloc_profile;
static uint8_t* profile;
static uint32_t profile_n;
static uintptr_t ro_next = EMU_RO_BASE, temp_next = EMU_TEMP_BASE;

static void profile_load(void) {
    FILE* f = fopen(carma_alloc_profile, "rb");
    long n;
    carma_alloc_profile = NULL; /* once */
    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        printf("alloc profile: cannot read it (%s)\n", f == NULL ? "open" : "size");
        abort();
    }
    profile = malloc((size_t)n);
    if (profile == NULL || fread(profile, 1, (size_t)n, f) != (size_t)n) {
        abort();
    }
    fclose(f);
    profile_n = (uint32_t)n;
    printf("alloc profile: %u allocations placed\n", profile_n);
}

static void* arena_alloc(size_t bytes, uintptr_t* next, uintptr_t end) {
    uintptr_t p = (*next + 7) & ~(uintptr_t)7;
    if (p + bytes > end) {
        return NULL;
    }
    *next = p + bytes;
    return (void*)p;
}

static int in_ro_arena(const void* p) {
    return (uintptr_t)p >= EMU_RO_BASE && (uintptr_t)p < EMU_RO_END;
}

static int in_arena(const void* p) {
    uintptr_t a = (uintptr_t)p;
    return (a >= EMU_RO_BASE && a < EMU_RO_END) || (a >= EMU_TEMP_BASE && a < EMU_TEMP_END);
}

void carma_alloc_arenas(uint32_t* ro_used, uint32_t* temp_used) {
    *ro_used = (uint32_t)(ro_next - EMU_RO_BASE);
    *temp_used = (uint32_t)(temp_next - EMU_TEMP_BASE);
}
#endif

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
    if (type == CARMA_MEM_RES_HEADER) {
        return "CARMA_RES_HEADER";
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

#ifdef CARMA_MEM_CLASSES
void carma_res_note(const char* what, const void* res, const void* caller) {
    static const void* seen[64];
    int i;
    for (i = 0; i < 64 && seen[i] != NULL; i++) {
        if (seen[i] == caller) {
            return;
        }
    }
    if (i < 64) {
        seen[i] = caller;
        printf("res race %s of a loaded resource %p by %p\n", what, res, caller);
    }
}
#endif

static void count_alloc(size_t size, unsigned type) {
#ifdef CARMA_MEM_CLASSES
    cur[type] += size;
    live[type]++;
    total_n[type]++;
    if (cur[type] > peak[type]) {
        peak[type] = cur[type];
    }
#else
    (void)type;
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
}

void* carma_alloc(size_t size, unsigned type) {
    hdr_t* h;

    type &= NCLASS - 1;
    alloc_seq++;
    if (carma_alloc_log) {
        printf("alloc %u %s %u\n", alloc_seq, class_name(type), (unsigned)size);
    }
#ifdef CARMA_EMU
    if (carma_alloc_profile != NULL) {
        profile_load();
    }
#endif
    if (carma_heap_limit != 0 && total_cur + size > carma_heap_limit) {
        carma_alloc_failures++;
        printf("mem FAIL %s %u B (in use %u, limit %u)\n", class_name(type), (unsigned)size,
            (unsigned)total_cur, (unsigned)carma_heap_limit);
        return NULL;
    }
#ifdef CARMA_WRITE_TRACK
    h = carma_write_track ? wt_alloc(size, type) : malloc(sizeof(hdr_t) + size);
#elif defined(CARMA_EMU)
    if (profile != NULL && alloc_seq <= profile_n && profile[alloc_seq - 1] == 'O') {
        /* no header in the flash data arena (16 bytes a block, ~7 000 blocks): freeing such a
         * block is a no-op anyway, carma_free() tells it by its address */
        void* p = arena_alloc(size, &ro_next, EMU_RO_END);
        if (p == NULL) {
            carma_alloc_failures++;
            return NULL;
        }
        count_alloc(size, type);
        return p;
    } else if (profile != NULL && alloc_seq <= profile_n && profile[alloc_seq - 1] == 'T') {
        h = arena_alloc(sizeof(hdr_t) + size, &temp_next, EMU_TEMP_END);
    } else {
        h = malloc(sizeof(hdr_t) + size);
    }
#else
    h = malloc(sizeof(hdr_t) + size);
#endif
    if (h == NULL) {
        carma_alloc_failures++;
        return NULL;
    }
    h->size = (uint32_t)size;
    h->type = (uint16_t)type;
    h->seq = alloc_seq;
#ifdef CARMA_WRITE_TRACK
    h->magic = carma_write_track ? MAGIC_WT : MAGIC;
#else
    h->magic = MAGIC;
#endif
    count_alloc(size, type);
    return h + 1;
}

void carma_free(void* p) {
    hdr_t* h;

    if (p == NULL) {
        return;
    }
#ifdef CARMA_EMU
    if (in_ro_arena(p)) {
        return; /* a block of the flash data arena: no header, never given back */
    }
#endif
    h = (hdr_t*)p - 1;
    if (carma_alloc_log) {
        printf("free %u\n", h->seq);
    }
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
#ifdef CARMA_EMU
    if (in_arena(h)) {
        return; /* the flash and emulator-only arenas never give memory back */
    }
#endif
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
#ifdef CARMA_EMU
    /* the snapshot builder's flash data arena: read-only once the race runs on the printer */
    return (uintptr_t)p >= EMU_RO_BASE && (uintptr_t)p < EMU_RO_END;
#else
    (void)p;
    return 0;
#endif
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
    uint8_t temp; /* a "temp" line printed (carma_mark_temp) */
    uint32_t read_pages, first_read; /* --read-track: pages read before any write, the first's frame */
    uintptr_t reader;                /* ... and who read it */
    uint8_t keep; /* a "keep" line printed (carma_mark_keep) */
    uintptr_t writer;
    uintptr_t site[WT_BT];
    uintptr_t chain[WT_BT]; /* the first writer's callers */
} wt_block_t;

typedef struct {
    uintptr_t addr;
    uint32_t pages, blocks;
} wt_writer_t;

/* Everything the tracker changes lives on the C heap, not in static memory: with
 * --write-statics the executable's .data/.bss are frozen too, and the SIGSEGV handler must not
 * fault itself. */
typedef struct {
    uint32_t seq;
    unsigned ram_blocks;
    size_t ram_bytes;
    wt_block_t* blocks;
    uint32_t nblocks, cap, free_list;
    uint32_t* owner; /* page number -> block index + 1 */
    int frozen;
    unsigned freeze_frame;
    wt_writer_t writers[WT_WRITERS];
    unsigned nwriters, writer_overflow;
    uint32_t pages_written;
    size_t new_bytes, freed_bytes;
    unsigned new_n, freed_n;
#ifdef CARMA_MEM_CLASSES
    size_t new_cls[NCLASS], freed_cls[NCLASS];
#endif
    /* static memory (--write-statics): the executable's writable range, pages written */
    uintptr_t st_start, st_end;
    uint8_t* st_written;
    uintptr_t* st_writer;
} wt_state_t;

static wt_state_t* W;
int carma_write_statics;

static void wt_init(void) {
    if (W == NULL) {
        W = calloc(1, sizeof(*W));
        W->owner = calloc((size_t)1 << 20, sizeof(uint32_t));
        if (W == NULL || W->owner == NULL) {
            abort();
        }
        W->free_list = 0xffffffffu;
    }
}

int carma_write_track;
int carma_read_track; /* the freeze makes the blocks inaccessible: reads are counted too */
const char* carma_write_enforce; /* a profile: the seq numbers of blocks a race writes */
extern char __executable_start[], etext[], __data_start[], _end[];
/* the PC test counts frames (plat_host.c); the render tests link this file without it */
unsigned carma_frame_count __attribute__((weak));

/* since the freeze: blocks allocated, frozen blocks freed (bytes, count) */
#ifdef CARMA_MEM_CLASSES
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

    wt_init();
    map = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (map == MAP_FAILED) {
        return NULL;
    }
    if (W->free_list != 0xffffffffu) {
        idx = W->free_list;
        W->free_list = W->blocks[idx].first_write; /* the free list reuses this field */
    } else {
        if (W->nblocks == W->cap) {
            W->cap = W->cap ? W->cap * 2 : 16384;
            W->blocks = realloc(W->blocks, W->cap * sizeof(wt_block_t));
            if (W->blocks == NULL) {
                abort();
            }
        }
        idx = W->nblocks++;
    }
    b = &W->blocks[idx];
    memset(b, 0, sizeof(*b));
    b->map = map;
    b->npages = (uint32_t)(bytes / WT_PAGE);
    b->size = (uint32_t)size;
    b->type = (uint16_t)type;
    b->used = 1;
    b->seq = alloc_seq;
    /* the caller chain: frame 0 is wt_alloc, 1 carma_alloc */
    n = backtrace(bt, WT_BT + 2);
    for (i = 2; i < (uint32_t)n && i - 2 < WT_BT; i++) {
        b->site[i - 2] = wt_in_exe((uintptr_t)bt[i]) ? wt_off((uintptr_t)bt[i]) : 0;
    }
    first = (uint32_t)((uintptr_t)map / WT_PAGE);
    for (i = 0; i < b->npages; i++) {
        W->owner[first + i] = idx + 1;
    }
    if (W->frozen) {
        W->new_bytes += size;
        W->new_n++;
#ifdef CARMA_MEM_CLASSES
        W->new_cls[type & (NCLASS - 1)] += size;
#endif
    }
    return (hdr_t*)map;
}

static void wt_free(hdr_t* h) {
    uint32_t first = (uint32_t)((uintptr_t)h / WT_PAGE);
    uint32_t idx = W->owner[first], i;
    wt_block_t* b;

    if (idx == 0 || W->blocks[idx - 1].map != (char*)h) {
        printf("mem FREE of an unknown tracked block: %p\n", (void*)(h + 1));
        abort();
    }
    b = &W->blocks[idx - 1];
    if (b->frozen) {
        W->freed_bytes += b->size;
        W->freed_n++;
#ifdef CARMA_MEM_CLASSES
        W->freed_cls[b->type & (NCLASS - 1)] += b->size;
#endif
    }
    for (i = 0; i < b->npages; i++) {
        W->owner[first + i] = 0;
    }
    munmap(b->map, (size_t)b->npages * WT_PAGE);
    b->used = 0;
    b->first_write = W->free_list;
    W->free_list = idx - 1;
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

/* The reader (--read-track): as above, but without backtrace(), whose unwinder loses its way in
 * the C library's string functions (no unwind data) and would read inaccessible blocks itself:
 * the first word on the interrupted stack that points into the executable's code. */
static uintptr_t wt_reader_of(void* ctx) {
    ucontext_t* uc = ctx;
    uintptr_t ip = (uintptr_t)uc->uc_mcontext.gregs[REG_EIP];
    const uintptr_t* sp = (const uintptr_t*)uc->uc_mcontext.gregs[REG_ESP];
    int i;

    if (wt_in_exe(ip)) {
        return wt_off(ip);
    }
    for (i = 0; i < 512; i++) {
        if (wt_in_exe(sp[i])) {
            return wt_off(sp[i]);
        }
    }
    return 0;
}

static void wt_segv(int sig, siginfo_t* si, void* ctx) {
    uintptr_t a = (uintptr_t)si->si_addr;
    uint32_t idx;

    if (W->st_written != NULL && a >= W->st_start && a < W->st_end) {
        uint32_t i = (uint32_t)((a - W->st_start) / WT_PAGE);
        mprotect((void*)(a & ~(uintptr_t)(WT_PAGE - 1)), WT_PAGE, PROT_READ | PROT_WRITE);
        if (!W->st_written[i]) {
            W->st_written[i] = 1;
            W->st_writer[i] = wt_writer_of(ctx, NULL);
        }
        return;
    }
    idx = W->owner[a / WT_PAGE];
    wt_block_t* b;
    uintptr_t w;
    unsigned i;

    if (idx == 0 || !W->blocks[idx - 1].frozen) {
        static const char msg[] = "write tracking: a fault outside the frozen heap\n";
        ssize_t r = write(2, msg, sizeof(msg) - 1);
        (void)r;
        signal(sig, SIG_DFL); /* the instruction faults again: the usual crash */
        return;
    }
    b = &W->blocks[idx - 1];
    if (carma_read_track && !(((ucontext_t*)ctx)->uc_mcontext.gregs[REG_ERR] & 2)) {
        /* a read (bit 1 of the page fault's error code: a write): readable from now */
        mprotect((void*)(a & ~(uintptr_t)(WT_PAGE - 1)), WT_PAGE, PROT_READ);
        if (b->read_pages++ == 0) {
            b->first_read = carma_frame_count;
            b->reader = wt_reader_of(ctx);
        }
        return;
    }
    mprotect((void*)(a & ~(uintptr_t)(WT_PAGE - 1)), WT_PAGE, PROT_READ | PROT_WRITE);
    if (b->written_pages++ == 0) {
        w = wt_writer_of(ctx, b->chain);
        b->first_write = carma_frame_count;
        b->writer = w;
    } else {
        w = wt_writer_of(ctx, NULL);
    }
    W->pages_written++;
    for (i = 0; i < W->nwriters && W->writers[i].addr != w; i++) {
    }
    if (i == W->nwriters) {
        if (W->nwriters == WT_WRITERS) {
            W->writer_overflow++;
            return;
        }
        W->writers[W->nwriters++].addr = w;
    }
    W->writers[i].pages++;
    if (b->written_pages == 1) {
        W->writers[i].blocks++;
    }
}

void carma_mem_freeze(void) {
    struct sigaction sa;
    uint32_t i, n = 0;
    size_t bytes = 0;

    uint8_t* keep = NULL;

    if (!carma_write_track || W->frozen) {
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
        keep = calloc(alloc_seq + 1, 1);
        while (fscanf(f, "%lu", &q) == 1) {
            if (q <= alloc_seq) {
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
    for (i = 0; i < W->nblocks; i++) {
        wt_block_t* b = &W->blocks[i];
        if (!b->used) {
            continue;
        }
        if (keep != NULL && keep[b->seq]) {
            b->ram = 1;
            W->ram_blocks++;
            W->ram_bytes += b->size;
            continue;
        }
        mprotect(b->map, (size_t)b->npages * WT_PAGE, carma_read_track ? PROT_NONE : PROT_READ);
        b->frozen = 1;
        n++;
        bytes += b->size;
    }
    free(keep);
    W->frozen = 1;
    W->freeze_frame = carma_frame_count;
    printf("write freeze at frame %u: %u blocks, %u B read-only from now", carma_frame_count, n,
        (unsigned)bytes);
    if (carma_write_enforce != NULL) {
        printf(" (profile %s: %u blocks, %u B stay writable)", carma_write_enforce, W->ram_blocks,
            (unsigned)W->ram_bytes);
    }
    printf("\n");
    if (carma_write_statics) {
        /* the executable's .data and .bss (the game's, BRender's, the PC test's own static
         * variables; not the C library's), last: from here on every first write to a page of
         * it faults and is counted */
        uint32_t np;
        W->st_start = (uintptr_t)__data_start & ~(uintptr_t)(WT_PAGE - 1);
        W->st_end = ((uintptr_t)_end + WT_PAGE - 1) & ~(uintptr_t)(WT_PAGE - 1);
        np = (uint32_t)((W->st_end - W->st_start) / WT_PAGE);
        W->st_written = calloc(np, 1);
        W->st_writer = calloc(np, sizeof(uintptr_t));
        printf("write freeze: static memory 0x%x-0x%x (%u pages) read-only from now\n",
            (unsigned)wt_off(W->st_start), (unsigned)wt_off(W->st_end), np);
        fflush(stdout);
        mprotect((void*)W->st_start, W->st_end - W->st_start, PROT_READ);
    }
}

int carma_mem_is_readonly(const void* p) {
    uint32_t idx;
    if (W == NULL || !W->frozen) {
        return 0;
    }
    idx = W->owner[(uintptr_t)p / WT_PAGE];
    return idx != 0 && W->blocks[idx - 1].frozen;
}

void carma_mark_ram(const void* p) {
    uint32_t idx;
    wt_block_t* b;
    if (W == NULL || p == NULL) {
        return;
    }
    idx = W->owner[(uintptr_t)p / WT_PAGE];
    if (idx == 0) {
        return; /* not a block of the heap (static memory, the stack) */
    }
    b = &W->blocks[idx - 1];
    if (!b->ram) {
        b->ram = 1;
        printf("ram %u\n", b->seq);
    }
}

void carma_mark_temp(const void* p) {
    uint32_t idx;
    wt_block_t* b;
    if (W == NULL || p == NULL) {
        return;
    }
    idx = W->owner[(uintptr_t)p / WT_PAGE];
    if (idx == 0) {
        return;
    }
    b = &W->blocks[idx - 1];
    if (!b->temp) {
        b->temp = 1;
        printf("temp %u\n", b->seq);
    }
}

unsigned carma_mem_seq(const void* p) {
    uint32_t idx;
    if (W == NULL || p == NULL) {
        return 0;
    }
    idx = W->owner[(uintptr_t)p / WT_PAGE];
    return idx == 0 ? 0 : W->blocks[idx - 1].seq;
}

void carma_mark_keep(const void* p) {
    uint32_t idx;
    wt_block_t* b;
    if (W == NULL || p == NULL) {
        return;
    }
    idx = W->owner[(uintptr_t)p / WT_PAGE];
    if (idx == 0) {
        return;
    }
    b = &W->blocks[idx - 1];
    if (!b->keep) {
        b->keep = 1;
        printf("keep %u\n", b->seq);
    }
}

static uint32_t wt_written_bytes(const wt_block_t* b) {
    uint32_t w = b->written_pages * WT_PAGE;
    return w < b->size ? w : b->size;
}

void carma_mem_write_report(const char* tag, int blocks) {
    size_t fz = 0, wr = 0, wr_blocks = 0;
    unsigned nf = 0, nw = 0, i, j;
#ifdef CARMA_MEM_CLASSES
    /* on the C heap: static memory may be frozen (--write-statics) */
    size_t* cf = calloc(3 * NCLASS, sizeof(size_t));
    size_t* cw = cf + NCLASS;
    size_t* cwb = cw + NCLASS;
    unsigned* nf_c = calloc(2 * NCLASS, sizeof(unsigned));
    unsigned* nw_c = nf_c + NCLASS;
#endif

    if (W == NULL || !W->frozen) {
#ifdef CARMA_MEM_CLASSES
        free(cf);
        free(nf_c);
#endif
        return;
    }
    for (i = 0; i < W->nblocks; i++) {
        const wt_block_t* b = &W->blocks[i];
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
        tag, W->freeze_frame, nf, (unsigned)fz, nw, (unsigned)wr_blocks, (unsigned)wr, W->new_n,
        (unsigned)W->new_bytes, (unsigned)total_cur, W->freed_n, (unsigned)W->freed_bytes);
#ifdef CARMA_MEM_CLASSES
    for (i = 0; i < NCLASS; i++) {
        if (cf[i] == 0 && W->new_cls[i] == 0 && W->freed_cls[i] == 0) {
            continue;
        }
        printf("write %s:   %-28s frozen %8u (%5u) written %8u (%5u blocks of %8u B) new %8u freed %8u\n",
            tag, class_name(i), (unsigned)cf[i], nf_c[i], (unsigned)cw[i], nw_c[i], (unsigned)cwb[i],
            (unsigned)W->new_cls[i], (unsigned)W->freed_cls[i]);
    }
#endif
#ifdef CARMA_MEM_CLASSES
    free(cf);
    free(nf_c);
#endif
    if (W->st_written != NULL) {
        /* wspage TAG OFFSET WRITER: the static pages written since the freeze */
        uint32_t np = (uint32_t)((W->st_end - W->st_start) / WT_PAGE), k, nw = 0;
        for (k = 0; k < np; k++) {
            nw += W->st_written[k];
        }
        printf("write %s: static memory: %u of %u pages written since the freeze\n", tag, nw, np);
        if (blocks) {
            printf("wstatic %s 0x%x 0x%x\n", tag, (unsigned)wt_off(W->st_start), (unsigned)wt_off(W->st_end));
            for (k = 0; k < np; k++) {
                if (W->st_written[k]) {
                    printf("wspage %s 0x%x 0x%x\n", tag, (unsigned)wt_off(W->st_start + k * WT_PAGE),
                        (unsigned)W->st_writer[k]);
                }
            }
        }
    }
    if (!blocks) {
        fflush(stdout);
        return;
    }
    for (i = 0; i < W->nwriters; i++) {
        printf("wwriter %s 0x%x pages %u blocks %u\n", tag, (unsigned)W->writers[i].addr,
            W->writers[i].pages, W->writers[i].blocks);
    }
    if (W->writer_overflow != 0) {
        printf("wwriter %s overflow %u pages\n", tag, W->writer_overflow);
    }
    /* wblk TAG SEQ CLASS SIZE PAGES WRITTEN_PAGES FIRST_WRITE_FRAME WRITER SITE x8 [CHAIN x8] */
    for (i = 0; i < W->nblocks; i++) {
        const wt_block_t* b = &W->blocks[i];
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
    if (carma_read_track) {
        /* rblk TAG SEQ READ_PAGES FIRST_READ_FRAME READER */
        for (i = 0; i < W->nblocks; i++) {
            const wt_block_t* b = &W->blocks[i];
            if (b->used && b->frozen) {
                printf("rblk %s %u %u %u 0x%x\n", tag, b->seq, b->read_pages, b->first_read, (unsigned)b->reader);
            }
        }
    }
    fflush(stdout);
}
#endif
