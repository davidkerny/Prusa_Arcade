/*
 * prusa_carma: the interface between Dethrace (engine/) and our platforms (port/).
 *
 * The engine calls into the port through Dethrace's own harness (tHarness_platform,
 * OS_*()), plus the hooks below, which are the only engine edits outside #ifdef blocks
 * that call them (all marked #ifdef PRUSA_CARMA).
 */
#ifndef CARMA_PORT_H
#define CARMA_PORT_H

#include <stddef.h>
#include <stdint.h>

/* ---- memory (port/mem_track.c) -----------------------------------------------------------
 * Every heap allocation of the engine goes through carma_alloc(): Dethrace's DRStdlibAllocate
 * (which BRender also uses once InstallDRMemCalls() ran), BRender's default allocator before
 * that, and the few direct malloc() calls. type = BRender / Dethrace memory class
 * (BR_MEMORY_*, kMem_*; names in gMem_names[]), 0 = plain malloc. */
void* carma_alloc(size_t size, unsigned type);
void carma_free(void* p);

/* Statistics. "mem" lines on stdout: current, peak, per type. */
void carma_mem_report(const char* tag);
void carma_mem_reset_peak(void);
size_t carma_mem_current(void);
size_t carma_mem_peak(void);
/* Emulated heap size: 0 = unlimited; otherwise an allocation that would take the payload
 * total above it fails (counted, printed) as it would on the printer. */
extern size_t carma_heap_limit;
extern unsigned carma_alloc_failures;

/* ---- platform (port/plat_host.c, later port/xb_*.c) --------------------------------------- */
/* Virtual time on the PC test: ms per presented frame. */
extern unsigned carma_frame_ms;
/* Frames presented so far. */
extern unsigned carma_frame_count;

#endif
