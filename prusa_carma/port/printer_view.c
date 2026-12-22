/*
 * The race drawn for the printer (CARMA_PRINTER, port/carma_tune.h): between the menus, which draw
 * the game's 320x200 screen as they are, and the race, carma_race_prepare() turns the back screen
 * into its 3D window alone. The window is the game's own centred view of 192x120 (screen size step
 * 4); the back screen keeps its 320x200 shape, but its pixels become a CARMA_VIEW_W x
 * CARMA_VIEW_H buffer whose address is moved back by the window's corner and whose rows are as
 * long as the window, so the renderer, which draws into the window (gRender_screen, a part of the
 * back screen), finds every pixel, and nothing else may draw there: the race's 2D drawing (borders,
 * headups, instruments, damage, icons, map) is off (displays.c, graphics.c, powerup.c), and texts
 * and pictures of its headups go to the platform as messages instead (carma_hud_message()). The
 * depth buffer gets the window's size too. On the printer the colour buffer lies in SRAM (the
 * display reads it by DMA), the depth buffer in the CPU-only CCM (tools/emu/printer.ld).
 *
 * carma_hud_update() collects what the platform's HUD shows, once a frame (graphics.c).
 */
#include "carma_tune.h"

#if CARMA_PRINTER

#include "brender.h"
#include "dr_types.h"
#include "globvars.h"
#include "globvrbm.h"
#include "graphics.h"
#include "init.h"
#include "opponent.h"
#include "constants.h"

#include "carma_port.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define VW CARMA_VIEW_W
#define VH CARMA_VIEW_H

extern int gRender_indent; /* init.c: the screen size step */
extern int gNasty_kludgey_cockpit_variable; /* mainloop.c */
void ToggleCockpit(void); /* controls.c */
extern int gWidth, gHeight; /* graphics.c: the 3D view */
extern int gCheckpoint, gCheckpoint_count, gCountdown, gLap, gTotal_laps, gTimer; /* globvars.c */
extern int gTotal_peds; /* pedestrn.c */
extern tGraf_spec gGraf_specs[2]; /* pc-all/allsys.c */

uint8_t carma_window_colour[VW * VH] __attribute__((section(".window_colour"), aligned(8)));
uint16_t carma_window_depth[VW * VH] __attribute__((section(".window_depth"), aligned(8)));
#ifdef __SANITIZE_ADDRESS__
/* the PC test: rows above and below the window, which only the printer would miss, are errors */
#include <sanitizer/asan_interface.h>
#define GUARD 16384
static struct {
    uint8_t above_colour[GUARD], colour[VW * VH], below_colour[GUARD];
    uint8_t above_depth[GUARD];
    uint16_t depth[VW * VH];
    uint8_t below_depth[GUARD];
} guarded __attribute__((aligned(8)));
#endif
int carma_race_on; /* carma_port.h */
int carma_window_active;
int carma_no_time_limit;
uint32_t carma_race_ms;
/* the 320x200 screens the menus drew in: not touched by the race (host_probe.c's rules) */
void* carma_old_back_pixels, * carma_old_depth_pixels;

static void window_pixelmap(br_pixelmap* pm, void* pixels, int row_bytes, int left, int top, int bpp) {
    pm->pixels = (char*)pixels - (ptrdiff_t)top * row_bytes - (ptrdiff_t)left * bpp;
    pm->row_bytes = (br_int_16)row_bytes;
    pm->flags &= ~BR_PMF_ROW_WHOLEPIXELS; /* rows are not a whole back screen wide */
}

/* Called right before the snapshot point, with the race loaded and nothing of it drawn yet. */
extern void carma_biggest_group(int* nvertices, int* nfaces);          /* brender prepmesh.c */
extern br_size_t carma_scratch_need(int nvertices, int nfaces);        /* softrend v1model.c */
extern void carma_shadow_reserve(void);                                /* graphics.c */
extern void carma_drugs_reserve(void);                                 /* powerup.c */
static int biggest_vertices, biggest_faces;

void carma_race_prepare(void) {
    uint8_t* colour = carma_window_colour;
    uint16_t* depth = carma_window_depth;
#ifdef __SANITIZE_ADDRESS__
    colour = guarded.colour;
    depth = guarded.depth;
    ASAN_POISON_MEMORY_REGION(guarded.above_colour, GUARD);
    ASAN_POISON_MEMORY_REGION(guarded.below_colour, 2 * GUARD);
    ASAN_POISON_MEMORY_REGION(guarded.below_depth, GUARD);
#endif
    /* the window: the game's screen size step for this size (init.c ReinitialiseRenderStuff:
     * 16 x 10 pixels a step on 320x200) */
    gRender_indent = (gGraf_specs[gGraf_spec_index].total_width - VW) / 32;
    /* the external camera: the game would leave the cockpit at its first race frame anyway
     * (mainloop.c gNasty_kludgey_cockpit_variable), after drawing with the cockpit's view */
    if (gProgram_state.cockpit_on) {
        ToggleCockpit();
    }
    gNasty_kludgey_cockpit_variable = 1;
    AdjustRenderScreenSize();
    if (gWidth != VW || gHeight != VH || gProgram_state.cockpit_on) {
        FatalError(kFatalError_AllocateOffScreenBuffer);
    }
    carma_old_back_pixels = gBack_screen->pixels;
    carma_old_depth_pixels = gDepth_buffer->pixels;
    window_pixelmap(gBack_screen, colour, VW, gRender_screen->base_x, gRender_screen->base_y, 1);
    gRender_screen->pixels = gBack_screen->pixels;
    gRender_screen->row_bytes = gBack_screen->row_bytes;
    gRender_screen->flags = gBack_screen->flags;
    /* the renderer reads depth from (0, 0) for the window's corner (RenderAFrame clears it so) */
    gDepth_buffer->pixels = depth;
    gDepth_buffer->row_bytes = VW * 2;
    gDepth_buffer->width = VW;
    gDepth_buffer->height = VH;
    gDepth_buffer->flags |= BR_PMF_ROW_WHOLEPIXELS;
    memset(colour, 0, sizeof(carma_window_colour));
    memset(depth, 0xff, sizeof(carma_window_depth));
    carma_window_active = 1;
    carma_biggest_group(&biggest_vertices, &biggest_faces); /* the registry stays with the builder */
}

void carma_race_reserve(void) {
    const br_size_t scratch = carma_scratch_need(biggest_vertices, biggest_faces);
    BrScratchFree(BrScratchAllocate(scratch));
    carma_shadow_reserve();
    carma_drugs_reserve();
}

/* The game's fancy headups are pictures (DATA/PIXELMAP/ *.PIX, LoadHeadupImages): their texts, by
 * the picture's index in loading.c gHeadup_image_info. */
static const char* const headup_texts[] = {
    "LADY", "GENT", "CODGER", "SPROG", "GO!", "1", "2", "3", "4", "5",
    "SPLATTER BONUS!", "PILEDRIVER BONUS!", "EXTRA STYLE BONUS!", "BONUS FOR ARTISTIC IMPRESSION",
    "2X COMBO BONUS!", "3X COMBO BONUS!", "4X COMBO BONUS!", "5X COMBO BONUS!",
    "\"NICE SHOT, SIR\"", "CUNNING STUNT BONUS!", "HEAD-ON BONUS!", "YOU WASTED 'EM!",
    "CHECKPOINT!", "OUT OF TIME!", "RACE COMPLETED!", "WASTED", "MAD", "GAME OVER", "BROKE",
    "YOU LOST", "YOU WON", "DEMO TIMEOUT!"
};

void carma_headup_image(int index, int lifetime) {
    if (index >= 0 && index < (int)(sizeof(headup_texts) / sizeof(headup_texts[0]))) {
        carma_headup_text(headup_texts[index], lifetime);
    }
}

void carma_hud_update(void) {
    const tCar_spec* car = &gProgram_state.current_car;
    carma_hud_t hud;
    int i;
    float mph;

    memset(&hud, 0, sizeof(hud));
    hud.timer_ms = gTimer;
    hud.race_ms = carma_race_ms;
    hud.countdown = (int8_t)(gCountdown > 0 && gCountdown <= 5 ? gCountdown : 0);
    hud.lap = (int16_t)gLap;
    hud.laps = (int16_t)gTotal_laps;
    hud.checkpoint = (int16_t)gCheckpoint;
    hud.checkpoints = (int16_t)gCheckpoint_count;
    hud.peds = (int16_t)gProgram_state.peds_killed;
    hud.peds_total = (int16_t)gTotal_peds;
    hud.credits = gProgram_state.credits_earned - gProgram_state.credits_lost;
    for (i = 0; i < COUNT_OF(car->damage_units); i++) {
        if (car->damage_units[i].damage_level > hud.damage) {
            hud.damage = (uint8_t)car->damage_units[i].damage_level;
        }
    }
    hud.wasted = car->knackered != 0;
    mph = car->speedo_speed * (WORLD_SCALE / 1600.0f * 3600000.0f); /* displays.c DoInstruments */
    hud.speed_mph = (int16_t)(mph < 0.f ? 0.f : mph > 999.f ? 999.f : mph);
    for (i = 0; i < gProgram_state.AI_vehicles.number_of_opponents; i++) {
        hud.opponents++;
        hud.opponents_wasted += GetCarSpec(eVehicle_opponent, i)->knackered != 0;
    }
    carma_hud_frame(&hud);
    carma_comment_frame(carma_no_time_limit ? 0 : hud.timer_ms, hud.speed_mph, car->car_master_actor->t.t.mat.m[1][1] < -0.3f);
}

#endif
