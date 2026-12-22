/*
 * The game's calls into its platform, sent to the builder's or the printer's set of functions
 * (port/xb_plat.h). In the game's RAM: the snapshot holds the builder's pointer, the printer
 * changes it to its own after unpacking (xb_boot.c).
 */
#include "xb_plat.h"

#include <stdlib.h>

const carma_plat_t* carma_plat = &carma_builder_plat;
void (*carma_key_handler)(void);
uint32_t carma_snapshot_ticks;

void carma_race_starting(void) {
    carma_heap_race_start();
    carma_race_on = 1; /* BRender's loaded resources have no headers from now on (resource.c) */
    carma_snapshot_point();
    carma_race_reserve();
    carma_plat->race_starting();
}

void carma_hud_frame(const carma_hud_t* hud) {
    carma_plat->hud_frame(hud);
}

void carma_hud_message(const char* text, int lifetime_ms) {
    carma_plat->hud_message(text, lifetime_ms);
}

void carma_race_over(int reason) {
    carma_plat->race_over(reason);
}

void carma_screen_wait(void) {
    carma_plat->screen_wait();
}

void carma_complaint(const char* what, const void* caller) {
    extern unsigned xb_missing; /* xb_log.c, both */
    extern uint32_t xb_missing_pc;
    (void)what;
    if (carma_builder_flag != 0) {
        abort();
    }
    xb_missing++;
    xb_missing_pc = (uint32_t)caller & ~1u;
}

unsigned carma_seed(void) {
    return carma_plat->seed();
}
