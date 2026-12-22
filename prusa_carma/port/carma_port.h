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

/* With CARMA_RES_APART the headers of BRender's resources (core/fw/resource.c), blocks of their own
 * while loading; the printer's image (port/xb_heap.c) tells by the address whether the race
 * itself allocated a block */
#define CARMA_MEM_RES_HEADER 126u
int carma_mem_is_race(const void* p);
/* set when the race starts, by carma_race_starting() after the placement rules (host_probe.c walks
 * the resources' children) and before the snapshot (defined in port/printer_view.c) */
extern int carma_race_on;
/* What the race still asks of a loaded resource's header (PC test: "res" lines, once a caller) */
#if defined(CARMA_MEM_CLASSES)
void carma_res_note(const char* what, const void* res, const void* caller);
#define CARMA_RES_NOTE(what, res) carma_res_note(what, res, __builtin_return_address(0))
#else
#define CARMA_RES_NOTE(what, res) ((void)0)
#endif

/* Statistics. "mem" lines on stdout: current, peak, per type. */
void carma_mem_report(const char* tag);
void carma_mem_reset_peak(void);
size_t carma_mem_current(void);
size_t carma_mem_peak(void);
/* Emulated heap size: 0 = unlimited; otherwise an allocation that would take the payload
 * total above it fails (counted, printed) as it would on the printer. */
extern size_t carma_heap_limit;
extern unsigned carma_alloc_failures;
/* With it, "alloc SEQ CLASS SIZE" for every allocation (comparing builds: the PC test and the
 * emulated M4 make the same allocations in the same order). */
extern int carma_alloc_log;
#ifdef CARMA_EMU
/* The snapshot builder's placement profile (mem_track.c; host_main.c --alloc-profile FILE) and
 * how much of its flash and emulator-only arenas the blocks took. */
extern const char* carma_alloc_profile;
void carma_alloc_arenas(uint32_t* ro_used, uint32_t* temp_used);
#endif

/* Write tracking (PC test only, CARMA_WRITE_TRACK, 32-bit): with carma_write_track set before
 * the first allocation every block gets pages of its own; carma_mem_freeze() makes all live
 * blocks read-only, and the first write to each page afterwards is counted (block, writer)
 * and let through. carma_mem_write_report() prints "write" lines, with blocks != 0 also the
 * writers and one "wblk" line per frozen block (tools/host_test/write_report.py resolves the
 * addresses; the PC test prints them at the script's last step). What a race writes
 * after loading is the state the printer must keep in RAM; the rest could stay in flash. */
extern int carma_write_track;
/* With it (--read-track), the freeze takes away the read access too: the first read of each page is
 * counted, and "rblk" lines at the script's last step tell which frozen blocks a race read at all
 * (tools/host_test/read_report.py): the others are candidates to leave the printer's image. */
extern int carma_read_track;
/* Enforcing a split: a file of allocation numbers (the "seq" of the wblk lines of written
 * blocks, tools/host_test/write_report.py --profile); those blocks stay writable at the freeze,
 * every other one is frozen, and its writes are the profile's misses. */
extern const char* carma_write_enforce;
/* With it, the freeze also makes the executable's static memory (.data, .bss) read-only and
 * counts the pages written: "wspage" lines (write_report.py maps them to variables). */
extern int carma_write_statics;
void carma_mem_freeze(void);
/* Whether p lies in data that stays read-only during a race (flash on the printer; on the PC
 * test a block frozen by the write tracking). BRender then skips its cache saves there
 * (softrend v1model.c). 0 everywhere else. */
int carma_mem_is_readonly(const void* p);
/* Write tracking only: the block holding p (any pointer into it) goes to RAM in a snapshot
 * whatever the profile says: a "ram SEQ" line (port/host_probe.c's rules by kind,
 * tools/emu/make_profile.py). */
void carma_mark_ram(const void* p);
/* Write tracking only: the block holding p is not used by a race at all and stays out of the
 * printer image (a "temp SEQ" line: the emulator-only arena, unmapped after a restore, so a
 * wrong rule shows as a miss in make snapshot-check). */
void carma_mark_temp(const void* p);
/* Write tracking only: the block holding p is read by a race though its class is left out of
 * the image (make_profile.py --temp): a "keep SEQ" line keeps it in flash (the identifiers of
 * materials and actors, which the race reads, among the strings). */
void carma_mark_keep(const void* p);
/* Write tracking only: the allocation number of the block holding p, 0 if none. */
unsigned carma_mem_seq(const void* p);
void carma_mem_write_report(const char* tag, int blocks);

/* ---- platform (port/plat_host.c, later port/xb_*.c) --------------------------------------- */
/* Virtual time on the PC test: ms per presented frame. */
extern unsigned carma_frame_ms;
/* Frames presented so far. */
extern unsigned carma_frame_count;
/* The game's random seed (init.c: upstream srand(time(NULL))): the PC test's runs repeat
 * exactly (plat_host.c: 1 or --seed N). */
unsigned carma_seed(void);
/* Called once a race is loaded, right before DoRace() (structur.c DoGame): nothing of the race
 * drawn yet, the allocations so far the same in every build: the snapshot point (HANDOFF.md,
 * phase C). The PC test freezes the heap there with --freeze-at-start; the emulator saves the
 * machine there with run.py --snapshot-at-start. */
void carma_race_starting(void);

/* ---- the race for the printer (CARMA_PRINTER; port/printer_view.c) ----------------------- */
/* Called with the race loaded and nothing drawn, right before carma_race_starting() (the
 * snapshot point): the back screen becomes the 192x120 window. */
void carma_race_prepare(void);
extern int carma_window_active;
/* Called right after the snapshot point: the race's own blocks that would grow while it runs, at
 * their biggest at once. The printer's heap for them is 10 KB: the renderer's scratch buffer and the
 * car's shadow outgrowing each other's holes ended 0.0.11's race after a minute or two. */
void carma_race_reserve(void);
/* The race's 45 seconds and what a kill adds to them, or no time limit: then the clock counts up and a barrel
 * with time in it pays credits. The game starts with the limit, the printer without (xb_game.c). */
extern int carma_no_time_limit;
extern uint32_t carma_race_ms; /* raced so far, without the countdown and pauses (mainloop.c CheckTimer()) */
/* What the platform's HUD shows, once a frame. */
typedef struct carma_hud_t {
    int32_t timer_ms;       /* race time left; stands still without a time limit */
    uint32_t race_ms;       /* raced so far */
    int32_t credits;        /* earned less lost */
    int16_t lap, laps, checkpoint, checkpoints;
    int16_t peds, peds_total;
    int16_t speed_mph;
    int8_t countdown;       /* 5..1 before the start, 0 once the race runs */
    uint8_t damage;         /* the worst of the car's 12 damage units, 0-99 */
    uint8_t wasted;         /* the player's car is out */
    uint8_t opponents, opponents_wasted;
} carma_hud_t;
/* Platform functions the race calls (plat_host.c on the PC and the snapshot builder,
 * port/xb_game.c on the printer): */
void carma_hud_frame(const carma_hud_t* hud);
void carma_hud_message(const char* text, int lifetime_ms);
/* The race has ended (reason: eRace_over_*, dr_types.h); on the printer it does not return. */
void carma_race_over(int reason);
/* The engine's "this can't happen" (allsys.c PDEnterDebugger, caller: who said it). Every place a race can reach
 * goes on sensibly after it, so the printer only counts it, with the functions its image lacks (xb_dispatch.c: the
 * pause menu shows them); everywhere else it ends the run, for a test to see. */
void carma_complaint(const char* what, const void* caller);
/* graphics.c, right before a frame's first pixel is drawn: the picture before it may still be on
 * its way to the display (what the game computes until here overlaps with that). */
void carma_screen_wait(void);
/* displays.c: a picture headup's text (index as in loading.c gHeadup_image_info). */
void carma_headup_image(int index, int lifetime_ms);
/* The commentator (port/comments.c): texts of the game's headups, its prat cam's events, a frame */
void carma_headup_text(const char* text, int lifetime_ms);
void carma_comment(int event);
void carma_comment_frame(int time_left_ms, int mph, int on_roof);
void carma_hud_update(void);

#endif
