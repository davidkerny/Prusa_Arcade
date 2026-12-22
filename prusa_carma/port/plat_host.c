/*
 * The PC test's platform: Dethrace's tHarness_platform without a window.
 *
 * - Time is virtual: each presented frame adds carma_frame_ms; Sleep() adds its argument; a
 *   loop that only polls the clock gets 1 ms per poll after 1000 polls, so waits end. Same
 *   inputs, same run.
 * - Keys come from the script (port/script.h), one step per presented frame.
 * - A "shot" saves the 8-bit back buffer through the current palette as a PPM.
 * - The run ends at the script's quit, after --max-frames, or when the game quits.
 *
 * Mirrors upstream's software path of harness/platforms/sdl2.c (Swap = present the back
 * buffer, PaletteChanged = new palette).
 */
#include "harness/config.h"
#include "harness/hooks.h"

#include "carma_port.h"
#include "carma_tune.h" /* CARMA_STATE_STACK, CARMA_STATE_LIGHTS */
#ifdef CARMA_BUILDER_PLAT
/* The printer's image (port/xb_plat.h) reaches these through its table: one set per life */
#include "xb_plat.h"
#define carma_race_starting builder_race_starting
#define carma_hud_frame builder_hud_frame
#define carma_hud_message builder_hud_message
#define carma_race_over builder_race_over
#define carma_seed builder_seed
#define carma_screen_wait builder_screen_wait
#endif
#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned carma_frame_ms = 40;
void carma_probe_report(const char* tag); /* host_probe.c */
void carma_probe_frame(void);
void carma_probe_models(const char* tag);
/* the probe reads the game's data itself: not while the race's reads are counted (--read-track) */
#ifdef CARMA_WRITE_TRACK
#define PROBE_OFF carma_read_track
#else
#define PROBE_OFF 0
#endif
unsigned carma_host_seed = 1; /* host_main.c --seed */

unsigned carma_seed(void) {
    return carma_host_seed;
}

void carma_screen_wait(void) {
}

#ifndef CARMA_BUILDER_PLAT /* there: xb_dispatch.c */
void carma_complaint(const char* what, const void* caller) {
    (void)caller;
    printf("*** complaint at frame %u: %s\n", carma_frame_count, what);
    fflush(stdout);
    abort();
}
#endif

int carma_freeze_at_start; /* host_main.c --freeze-at-start */

extern unsigned carma_monkey_seed; /* host_monkey.c */
extern int carma_monkey_keys(uint32_t keys[8]);
extern unsigned carma_massacre;
extern void carma_massacre_frame(void);
static int race_started;

void carma_race_starting(void) {
    extern void carma_probe_race_start(void); /* host_probe.c, both */
    extern void carma_probe_materials(void);
    printf("race starting at frame %u\n", carma_frame_count);
    race_started = 1;
    carma_probe_race_start();
    carma_probe_materials();
#ifdef CARMA_FUNC_TRACE
    if (carma_freeze_at_start) {
        extern void carma_func_trace_start(void); /* func_trace.c */
        carma_func_trace_start();
    }
#endif
#ifdef CARMA_WRITE_TRACK
    if (carma_freeze_at_start && carma_write_track) {
        extern void carma_snapshot_rules(void); /* host_probe.c */
        carma_snapshot_rules();
#if CARMA_PRINTER
        carma_race_on = 1; /* before the freeze: the race's own state */
#endif
        carma_mem_freeze();
    }
#endif
#if CARMA_PRINTER
    carma_race_on = 1; /* BRender's loaded resources have no headers from now on (resource.c) */
#endif
#ifdef CARMA_EMU
    {
        uint32_t ro, temp;
        carma_alloc_arenas(&ro, &temp);
        printf("arenas at the race start: flash data %u B, emulator-only %u B, heap in use %u B\n",
            (unsigned)ro, (unsigned)temp, (unsigned)carma_mem_current());
    }
#endif
#if CARMA_PRINTER && !defined(CARMA_BUILDER_PLAT)
    carma_race_reserve(); /* as xb_dispatch.c does in the printer's image */
#endif
}

unsigned carma_frame_count;

/* set by port/host_main.c */
const char* host_shot_dir = ".";
unsigned host_max_frames = 3000;
int host_quiet;

static br_uint_32 key_state[8];
static void (*key_handler)(void);
static br_uint_32 vtime = 1000;
static unsigned idle_polls;
static br_uint_32 palette[256];
static int window_w, window_h;
static unsigned shots_taken;

extern void QuitGame(void);

#if CARMA_PRINTER
/* The printer's race (port/printer_view.c): the HUD's numbers and messages, in the log. */
static carma_hud_t last_hud;
static unsigned hud_frames;

void carma_hud_frame(const carma_hud_t* hud) {
    last_hud = *hud;
    hud_frames++;
}

void carma_hud_message(const char* text, int lifetime_ms) {
    char s[80];
    unsigned i, n = 0;
    for (i = 0; text[i] != '\0' && n < sizeof(s) - 1; i++) {
        if ((unsigned char)text[i] >= 0x20 && (unsigned char)text[i] < 0x7f) {
            s[n++] = text[i]; /* without the game's font codes (0xF8..0xFF) */
        }
    }
    s[n] = '\0';
    if (n != 0 && strspn(s, " ") != n) {
        printf("hud message frame %u: %s (%d ms)\n", carma_frame_count, s, lifetime_ms);
    }
}

static void hud_report(const char* tag) {
    const carma_hud_t* h = &last_hud;
    printf("hud %s: timer %d ms, raced %u ms, countdown %d, lap %d/%d, checkpoint %d/%d, peds %d/%d, credits %d, speed %d mph, "
           "damage %u, wasted %u, opponents %u (wasted %u), %u frames\n",
        tag, (int)h->timer_ms, (unsigned)h->race_ms, h->countdown, h->lap, h->laps, h->checkpoint, h->checkpoints, h->peds, h->peds_total,
        (int)h->credits, h->speed_mph, h->damage, h->wasted, h->opponents, h->opponents_wasted, hud_frames);
}

static void end_run(int code, const char* why);
void carma_race_over(int reason) {
    printf("race over at frame %u: reason %d\n", carma_frame_count, reason);
    hud_report("over");
#ifdef CARMA_WRITE_TRACK
    if (carma_monkey_seed != 0) {
        carma_mem_write_report("race", 1);
    }
#endif
#ifdef CARMA_FUNC_TRACE
    {
        extern void carma_func_trace_report(const char* tag);
        carma_func_trace_report("race");
    }
#endif
    end_run(0, "race over");
}
#endif

static void save_ppm(br_pixelmap* pm, const char* name) {
    char path[512];
    FILE* f;
    int x, y;
    const unsigned char* row;
#if CARMA_PRINTER
    br_pixelmap window;
    if (carma_window_active) {
        /* the back screen is the 3D window alone (its pixels moved back by the window's corner) */
        extern br_pixelmap* gRender_screen;
        window = *pm;
        window.width = CARMA_VIEW_W;
        window.height = CARMA_VIEW_H;
        window.pixels = (char*)pm->pixels + gRender_screen->base_y * pm->row_bytes + gRender_screen->base_x;
        pm = &window;
    }
#endif

    snprintf(path, sizeof(path), "%s/%s.ppm", host_shot_dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        printf("shot: cannot write %s\n", path);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", pm->width, pm->height);
    for (y = 0; y < pm->height; y++) {
        row = (const unsigned char*)pm->pixels + (size_t)y * pm->row_bytes;
        for (x = 0; x < pm->width; x++) {
            br_uint_32 c = palette[row[x]];
            unsigned char rgb[3] = { (unsigned char)BR_RED(c), (unsigned char)BR_GRN(c), (unsigned char)BR_BLU(c) };
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
    shots_taken++;
    printf("snap %u %s %dx%d\n", carma_frame_count, name, pm->width, pm->height);
}

extern int carma_df_stack_peak; /* engine/brender/core/fw/datafile.c */
extern int carma_state_stack_peak, carma_state_stack_overflows; /* softrend rndstate.c */
extern int carma_lights_peak; /* v1db enables.c */
extern void carma_files_report(const char* tag); /* os_host.c */
#ifdef PRUSA_CARMA_PRIM_STATS
extern void carma_prim_stats_print(void); /* pentprim match.c */
extern void carma_prim_stats_reset(void);
#endif

static void end_run(int code, const char* why) {
    printf("quit frame %u time %u ms: %s\n", carma_frame_count, (unsigned)vtime, why);
    printf("datafile stack peak %d of 64\n", carma_df_stack_peak);
    printf("renderer state stack peak %d of %d, overflows %d; lights peak %d of %d\n",
        carma_state_stack_peak, CARMA_STATE_STACK, carma_state_stack_overflows, carma_lights_peak,
        CARMA_STATE_LIGHTS);
    carma_mem_report("end");
    fflush(stdout);
    exit(code);
}

/* One script step per presented frame. */
static void next_frame(br_pixelmap* back_buffer) {
    const script_step_t* s;
    const uint32_t* keys;
    int changed;

    carma_frame_count++;
    if (!PROBE_OFF) {
        carma_probe_frame();
    }
    vtime += carma_frame_ms;
    idle_polls = 0;

    keys = script_keys(carma_frame_count);
    s = script_at(carma_frame_count);
    if (carma_massacre != 0 && race_started) {
        carma_massacre_frame();
    }
    if (carma_monkey_seed != 0 && race_started) {
        /* the script is only for the way into the race */
        static const script_step_t last = { .mem = "race", .quit = 1 };
        static uint32_t monkey[8];
        s = carma_monkey_keys(monkey) ? &last : NULL;
        keys = monkey;
    }
    changed = memcmp(keys, key_state, sizeof(key_state)) != 0;
    memcpy(key_state, keys, sizeof(key_state));
    if (changed && key_handler != NULL) {
        key_handler();
    }
    if (s != NULL) {
        if (s->shot[0] != '\0' && back_buffer != NULL) {
            save_ppm(back_buffer, s->shot);
        }
        if (s->mem[0] != '\0') {
            carma_mem_report(s->mem);
            carma_files_report(s->mem);
            if (!PROBE_OFF) {
                carma_probe_report(s->mem);
#if CARMA_PRINTER
                hud_report(s->mem);
#endif
                carma_probe_models(s->mem);
            }
#ifdef CARMA_WRITE_TRACK
            carma_mem_write_report(s->mem, s->quit);
#endif
#ifdef PRUSA_CARMA_PRIM_STATS
            /* the rasterisers drawn with since the last mem step */
            printf("prims %s:\n", s->mem);
            carma_prim_stats_print();
            carma_prim_stats_reset();
#endif
        }
        if (s->reset) {
            carma_mem_reset_peak();
        }
#ifdef CARMA_WRITE_TRACK
        if (s->freeze && !carma_freeze_at_start) {
            extern void carma_snapshot_rules(void); /* host_probe.c */
            if (carma_write_track) {
                carma_snapshot_rules();
            }
            carma_mem_freeze();
        }
#endif
#ifdef CARMA_EMU
        if (s->freeze) {
            /* the snapshot builder: where the blocks went (mem_track.c) */
            uint32_t ro, temp;
            carma_alloc_arenas(&ro, &temp);
            printf("arenas at frame %u: flash data %u B, emulator-only %u B, heap in use %u B\n",
                carma_frame_count, (unsigned)ro, (unsigned)temp, (unsigned)carma_mem_current());
        }
#endif
#ifdef CARMA_FUNC_TRACE
        if (s->freeze && !carma_freeze_at_start) {
            extern void carma_func_trace_start(void); /* func_trace.c */
            carma_func_trace_start();
        }
        if (s->mem[0] != '\0' && s->quit) {
            extern void carma_func_trace_report(const char* tag);
            carma_func_trace_report(s->mem);
        }
#endif
        if (s->attract) {
            extern int gAttracted_pedestrians; /* pedestrn.c */
            gAttracted_pedestrians = 1;
            printf("pedestrians attracted at frame %u\n", carma_frame_count);
        }
        if (s->screen) {
            extern void SetScreenSize(int pNew_size); /* init.c */
            extern void AdjustRenderScreenSize(void); /* graphics.c */
            extern int gWidth, gHeight;               /* graphics.c: the 3D view */
            SetScreenSize(s->screen - 1);
            AdjustRenderScreenSize();
            printf("screen size step %d at frame %u: 3D view %dx%d\n", s->screen - 1, carma_frame_count, gWidth,
                gHeight);
        }
        if (s->quit) {
            end_run(0, "script");
        }
    }
    if (carma_frame_count >= host_max_frames) {
        end_run(0, "max frames");
    }
}

static void Host_ProcessWindowMessages(void) {
    /* Menus poll here between frames; a long wait without a frame counts as one. */
    if (++idle_polls > 5000) {
        next_frame(NULL);
    }
}

static void Host_SetKeyHandler(void (*handler_func)(void)) {
    key_handler = handler_func;
#ifdef CARMA_BUILDER_PLAT
    carma_key_handler = handler_func; /* the printer's platform calls it after the snapshot */
#endif
}

static void Host_GetKeyboardState(br_uint_32* buffer) {
    memcpy(buffer, key_state, sizeof(key_state));
}

static int Host_GetMouseButtons(int* pButton1, int* pButton2) {
    *pButton1 = 0;
    *pButton2 = 0;
    return 0;
}

static int Host_GetMousePosition(int* pX, int* pY) {
    *pX = 0;
    *pY = 0;
    return 0;
}

static void Host_Sleep(br_uint_32 ms) {
    vtime += ms;
}

static br_uint_32 Host_GetTicks(void) {
    if (++idle_polls > 1000) {
        vtime++;
    }
#ifdef CARMA_BUILDER_PLAT
    carma_snapshot_ticks = vtime; /* the last time the game read: the printer's clock goes on */
#endif
    return vtime;
}

static int Host_ShowErrorMessage(char* title, char* message) {
    printf("*** %s: %s\n", title, message);
    return 0;
}

static void Host_CreateWindow(const char* title, int width, int height, tHarness_window_type window_type) {
    (void)title;
    (void)window_type;
    window_w = width;
    window_h = height;
    printf("window %dx%d\n", width, height);
}

static void Host_DestroyWindow(void) {
}

static int Host_SetWindowPos(void* hWnd, int x, int y, int nWidth, int nHeight) {
    (void)hWnd;
    (void)x;
    (void)y;
    (void)nWidth;
    (void)nHeight;
    return 0;
}

static int Host_ShowCursor(int show) {
    (void)show;
    return 0;
}

static void Host_Swap(br_pixelmap* back_buffer) {
    next_frame(back_buffer);
}

static void Host_PaletteChanged(br_colour entries[256]) {
    memcpy(palette, entries, sizeof(palette));
}

static void Host_GetViewport(int* x, int* y, float* width_multiplier, float* height_multiplier) {
    *x = 0;
    *y = 0;
    *width_multiplier = 1.0f;
    *height_multiplier = 1.0f;
}

static int Host_Platform_Init(tHarness_platform* platform) {
    memset(platform, 0, sizeof(*platform));
    platform->ProcessWindowMessages = Host_ProcessWindowMessages;
    platform->Sleep = Host_Sleep;
    platform->GetTicks = Host_GetTicks;
    platform->ShowCursor = Host_ShowCursor;
    platform->SetWindowPos = Host_SetWindowPos;
    platform->DestroyWindow = Host_DestroyWindow;
    platform->SetKeyHandler = Host_SetKeyHandler;
    platform->GetKeyboardState = Host_GetKeyboardState;
    platform->GetMousePosition = Host_GetMousePosition;
    platform->GetMouseButtons = Host_GetMouseButtons;
    platform->ShowErrorMessage = Host_ShowErrorMessage;
    platform->CreateWindow_ = Host_CreateWindow;
    platform->Swap = Host_Swap;
    platform->PaletteChanged = Host_PaletteChanged;
    platform->GetViewport = Host_GetViewport;
    return 0;
}

const tPlatform_bootstrap CARMA_bootstrap = {
    "carma",
    "prusa_carma headless test platform",
    ePlatform_cap_software,
    Host_Platform_Init,
};

#ifdef CARMA_BUILDER_PLAT
#undef carma_race_starting
#undef carma_hud_frame
#undef carma_hud_message
#undef carma_race_over
#undef carma_seed
#undef carma_screen_wait
const carma_plat_t carma_builder_plat = {
    builder_race_starting,
    builder_hud_frame,
    builder_hud_message,
    builder_race_over,
    builder_seed,
    builder_screen_wait,
};
#endif
