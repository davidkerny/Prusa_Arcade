/*
 * The printer's platform of the game (port/xb_plat.h): what Dethrace asks of its harness
 * (display, palette, keys, clock) on the board, through the display, HUD and controls module
 * port/xb_game_io.c. xb_boot.c calls xb_game_start() once the game's RAM is back, and then
 * jumps into the race; from then on the race loop calls the functions here.
 *
 * Controls (Kerny, MEETINGS.md): the touchscreen's left part is the PC's up and down arrows
 * (throttle above, brake and reverse below), its right part recovery and repair; the knob turns
 * the wheel, pressed it is the handbrake, held 4 s it opens the printer's own menu (continue,
 * restart the race, time limit, picture). The game's keys are pressed through its own key map, so whatever keys the
 * demo's KEYMAP_0.TXT gives an action, the action works.
 */
#include "carma_tune.h"

#include "brender.h"
#include "harness/config.h"
#include "harness/hooks.h"
#include "constants.h" /* KEYMAP_* */
#include "dr_types.h"
#include "globvars.h"

#include "xb_plat.h"
#include "xb_game_io.h"

#include "audio.h"
#include "board.h"
#include "fans.h"
#include "lcd.h"
#include "leds.h"
#include "touch.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int xb_printf(const char* fmt, ...);
void xb_fatal(const char* what) __attribute__((noreturn));
void xb_error_screen(const char* title, const char* msg, const uint32_t* frame) __attribute__((noreturn));

extern unsigned xb_missing; /* xb_log.c */
extern uint32_t xb_missing_pc;
extern tU8 gScan_code[123][2];      /* pc-all/allsys.c: the game's key index -> scancodes */
extern int gKey_mapping[67];        /* input.c: action slot -> the game's key index */
extern br_pixelmap* gCurrent_palette; /* graphics.c */
extern tHarness_platform gHarness_platform; /* harness/harness.c */

/* The car's action slots (controls.c PollCarControls, KEYMAP_*) */
#define SLOT_LEFT 46
#define SLOT_RIGHT 47
#define SLOT_ACCELERATE 48
#define SLOT_BRAKE 49
#define SLOT_HANDBRAKE 53

static br_uint_32 key_state[8];
static uint32_t clock_offset; /* the game's clock = g_ms - clock_offset */
static uint32_t paused_ms;    /* time in the menu, taken out of the game's clock */
static uint32_t fps_t0, fps_frames, fps10;
static char message[XGIO_MESSAGE_MAX + 1];
static uint32_t message_until;
static xgio_hud_t hud; /* the last one shown */
static uint32_t race_ms;
static uint8_t race_running, menu_shown;

static void press(int slot) {
    int key = gKey_mapping[slot];
    unsigned scan;
    if (key < 0 || key >= 123) {
        return;
    }
    scan = gScan_code[key][0] != 0 ? gScan_code[key][0] : gScan_code[key][1];
    if (scan != 0) {
        key_state[scan >> 5] |= 1u << (scan & 31);
    }
}

static uint32_t now_ms(void) {
    return g_ms - paused_ms;
}

/* Where a frame's time goes: [0] from the picture's hand-over to the first pixel of the next one (physics,
 * opponents, pedestrians), [1] waiting there for the display, [2] drawing */
static uint32_t stage_ms[3], stage_t0;
/* The whole race, or since the menu changed the picture: whoever opens the menu has held the handbrake for 4 s, so
 * what is measured right before it is a car standing still */
static struct {
    uint32_t frames, ms, stage_ms[3], low10; /* low10: the slowest 32 frames, fps x 10 */
} race;

static void stage_done(int stage) {
    const uint32_t now = g_ms;
    stage_ms[stage] += now - stage_t0;
    stage_t0 = now;
}

/* The game is about to draw: the last picture must be out (carma_screen_wait()) */
static void screen_wait(void) {
    stage_done(0);
    xgio_wait();
    stage_done(1);
}

/* The back screen is the game's 192x120 window (port/printer_view.c). Returns while the display
 * still gets it: the game waits before it draws the next one (carma_screen_wait()). */
extern uint8_t carma_window_colour[];
extern uint16_t carma_window_depth[];
static void present(void) {
    xgio_push(carma_window_colour, CARMA_VIEW_W, CARMA_VIEW_H, CARMA_VIEW_W);
}

/* ---- a new race: a reset, the snapshot unpacked again ---------------------------------- */
/* The menu's choices go with it, in the RAM, which a reset leaves alone. How much of it the bootloader then uses for
 * itself nobody here knows, so all the RAM that the old race needs no more is filled with them, and the start looks
 * for a copy that is left. Whatever it finds it wipes: the reset button and the power switch give the defaults. A copy
 * is good at its own address only: the start's stack lies in there too, and an interrupt could put another on it. */
#define KEPT 0x4D524140u /* the choices are its lowest bits; its complement follows */
#define KEPT_TIME_LIMIT 1u
#define KEPT_STRIPES 2u

extern uint32_t _estack[]; /* printer.ld: the end of the SRAM, where the heap behind the window ends */
static uint32_t* const kept_areas[][2] = {
    { (uint32_t*)carma_window_colour, _estack },
    { (uint32_t*)carma_window_depth, (uint32_t*)(carma_window_depth + CARMA_VIEW_W * CARMA_VIEW_H) },
};
static uint8_t kept; /* the choices found, never 0 then */

static void __attribute__((noreturn)) restart(void) {
    const uint32_t v = KEPT | (carma_no_time_limit ? 0 : KEPT_TIME_LIMIT) | (xgio_interlaced() ? KEPT_STRIPES : 0);
    unsigned i;
    uint32_t* p;

    lcd_fill(0, 0, LCD_W, LCD_H, 0x000000);
    __disable_irq();
    for (i = 0; i < 2; i++) {
        for (p = kept_areas[i][0]; p < kept_areas[i][1]; p += 2) {
            p[0] = v ^ (uint32_t)p;
            p[1] = ~v;
        }
    }
    board_reboot();
}

static void read_kept(void) {
    unsigned i;
    uint32_t* p;

    for (i = 0; i < 2; i++) {
        for (p = kept_areas[i][0]; p < kept_areas[i][1]; p += 2) {
            const uint32_t v = p[0] ^ (uint32_t)p;
            if ((v & ~3u) == KEPT && p[1] == ~v) {
                kept = (uint8_t)v;
                p[0] = 0;
            }
        }
    }
}

/* ---- the printer's menu: the knob held 4 s -------------------------------------------- */
enum { MENU_CONTINUE, MENU_RESTART, MENU_TIME, MENU_PICTURE, MENU_CHOICES };

static unsigned race_fps10(void) { /* float: a race may last for days now */
    return race.ms != 0 ? (unsigned)((float)race.frames * 10000.f / (float)race.ms) : 0;
}

static void menu(void) {
    char fps[40], times[40], touch[40], missing[40];
    const char* items[] = { "Continue", "Restart the race", NULL, NULL, fps, times, touch, missing };
    const unsigned all10 = race_fps10(), n = race.frames != 0 ? race.frames : 1;
    uint32_t t0 = g_ms, silent, errors;
    int selected = MENU_CONTINUE;
    xgio_input_t in;

    /* right before the menu, the race on average, its slowest 32 frames */
    snprintf(fps, sizeof(fps), "fps %u.%u race %u.%u low %u.%u", (unsigned)(fps10 / 10), (unsigned)(fps10 % 10),
        all10 / 10, all10 % 10, (unsigned)(race.low10 / 10), (unsigned)(race.low10 % 10));
    /* a frame's milliseconds in the race: the game's sums, the wait for the display, drawing */
    snprintf(times, sizeof(times), "game %u wait %u draw %u ms", (unsigned)(race.stage_ms[0] / n),
        (unsigned)(race.stage_ms[1] / n), (unsigned)(race.stage_ms[2] / n));
    xgio_touch_stats(&silent, &errors);
    snprintf(touch, sizeof(touch), "touch quiet %u ms, err %u", (unsigned)silent, (unsigned)errors);
    /* xb_log.c: for the bug report */
    snprintf(missing, sizeof(missing), "no code %u: %08x", xb_missing, (unsigned)xb_missing_pc);
    xgio_wait();
    leds_off();
    present(); /* both halves of an interlaced picture from one frame */
    for (;;) {
        items[MENU_TIME] = carma_no_time_limit ? "Time limit: none" : "Time limit: original";
        items[MENU_PICTURE] = xgio_interlaced() ? "Picture: striped, faster" : "Picture: whole";
        xgio_message_box("PAUSED, " XB_VERSION, items, xb_missing != 0 ? 8 : 7, selected);
        board_kick_watchdog();
        xgio_input(&in, g_ms);
        selected += in.detents;
        selected = selected < 0 ? 0 : selected >= MENU_CHOICES ? MENU_CHOICES - 1 : selected;
        if (in.click) {
            if (selected == MENU_TIME) {
                carma_no_time_limit = !carma_no_time_limit;
            } else if (selected == MENU_PICTURE) {
                xgio_interlace(!xgio_interlaced());
                memset(&race, 0, sizeof(race));
            } else {
                break;
            }
        }
    }
    if (selected == MENU_RESTART) {
        restart();
    }
    paused_ms += g_ms - t0;
    if (message_until != 0) {
        message_until += g_ms - t0;
    }
}

/* ---- keys ------------------------------------------------------------------------------ */
static void poll_keys(void) {
    xgio_input_t in;
    br_uint_32 before[8];

    memcpy(before, key_state, sizeof(before));
    memset(key_state, 0, sizeof(key_state));
    xgio_input(&in, g_ms);
    if (in.menu) {
        menu();
        menu_shown = 1;
        if (carma_key_handler != NULL) {
            carma_key_handler(); /* nothing held any more, the handbrake least of all */
        }
        return;
    }
    if (in.accelerate) {
        press(SLOT_ACCELERATE);
    }
    if (in.brake) {
        press(SLOT_BRAKE);
    }
    if (in.steer < 0) {
        press(SLOT_LEFT);
    } else if (in.steer > 0) {
        press(SLOT_RIGHT);
    }
    if (in.handbrake) {
        press(SLOT_HANDBRAKE);
    }
    if (in.recover) {
        press(KEYMAP_RECOVERY); /* one frame: the game cancels a recovery pressed again */
    }
    if (in.repair) {
        press(KEYMAP_REPAIR);
    }
    if (memcmp(before, key_state, sizeof(before)) != 0 && carma_key_handler != NULL) {
        carma_key_handler(); /* the game reads the new state (allsys.c KeyboardHandler) */
    }
}

static void P_ProcessWindowMessages(void) {
    board_kick_watchdog();
}

static void P_SetKeyHandler(void (*handler_func)(void)) {
    carma_key_handler = handler_func;
}

static void P_GetKeyboardState(br_uint_32* buffer) {
    memcpy(buffer, key_state, sizeof(key_state));
}

static int P_GetMouseButtons(int* a, int* b) {
    *a = 0;
    *b = 0;
    return 0;
}

static int P_GetMousePosition(int* x, int* y) {
    *x = 0;
    *y = 0;
    return 0;
}

/* ---- the clock ------------------------------------------------------------------------- */
static br_uint_32 P_GetTicks(void) {
    return now_ms() - clock_offset;
}

static void P_Sleep(br_uint_32 ms) {
    board_delay_ms(ms);
}

/* ---- the picture ------------------------------------------------------------------------ */
static void P_Swap(br_pixelmap* back_buffer) {
    int i;
    (void)back_buffer;
    stage_done(2);
    xgio_wait();
    leds_update(g_ms, race_running, 0, false); /* on the display's bus */
    present();
    board_kick_watchdog();
    if (++fps_frames >= 32) {
        const uint32_t ms = g_ms - fps_t0 + 1;
        fps10 = fps_frames * 10000u / ms;
        xb_printf("%u.%u fps, game %u wait %u draw %u ms, heap %u\n", (unsigned)(fps10 / 10), (unsigned)(fps10 % 10),
            (unsigned)(stage_ms[0] / fps_frames), (unsigned)(stage_ms[1] / fps_frames), (unsigned)(stage_ms[2] / fps_frames),
            (unsigned)carma_heap_race_used());
        race.frames += fps_frames;
        race.ms += ms;
        if (race.low10 == 0 || fps10 < race.low10) {
            race.low10 = fps10;
        }
        for (i = 0; i < 3; i++) {
            race.stage_ms[i] += stage_ms[i];
            stage_ms[i] = 0;
        }
        fps_t0 = g_ms;
        fps_frames = 0;
    }
    poll_keys();
    if (menu_shown) { /* its time is nobody's */
        menu_shown = 0;
        fps_t0 = stage_t0 = g_ms;
        fps_frames = 0;
        memset(stage_ms, 0, sizeof(stage_ms));
    }
}

static void P_PaletteChanged(br_colour entries[256]) {
    uint32_t rgb[256];
    int i;
    for (i = 0; i < 256; i++) {
        rgb[i] = (uint32_t)(BR_RED(entries[i]) << 16 | BR_GRN(entries[i]) << 8 | BR_BLU(entries[i]));
    }
    xgio_set_palette(rgb);
}

static int P_ShowErrorMessage(char* title, char* message) {
    xb_error_screen(title != NULL && title[0] != '\0' ? title : "Carmageddon", message, NULL);
}

static void P_nothing(void) {
}

static int P_SetWindowPos(void* w, int x, int y, int nw, int nh) {
    (void)w;
    (void)x;
    (void)y;
    (void)nw;
    (void)nh;
    return 0;
}

static int P_ShowCursor(int show) {
    (void)show;
    return 0;
}

static void P_CreateWindow(const char* title, int w, int h, tHarness_window_type type) {
    (void)title;
    (void)w;
    (void)h;
    (void)type;
}

static void P_GetViewport(int* x, int* y, float* width_multiplier, float* height_multiplier) {
    *x = 0;
    *y = 0;
    *width_multiplier = 1.f;
    *height_multiplier = 1.f;
}

/* ---- the race (port/xb_dispatch.c) ------------------------------------------------------ */
static void race_starting(void) {
    uint32_t r = g_ms;
    int i;
    /* the race of the snapshot would always have the same random numbers: stir them with the
     * chip's generator (48 MHz from the PLL's Q output, clocks on in board.c) */
    RCC->AHB2ENR |= RCC_AHB2ENR_RNGEN;
    __DSB();
    RNG->CR = RNG_CR_RNGEN;
    for (i = 0; i < 100000 && !(RNG->SR & RNG_SR_DRDY); i++) {
    }
    if (RNG->SR & RNG_SR_DRDY) {
        r ^= RNG->DR;
    }
    RNG->CR = 0;
    srand(r);
    carma_no_time_limit = !(kept & KEPT_TIME_LIMIT); /* Kerny: 45 seconds are no race (MEETINGS.md, 0.0.14) */
    race_running = 1;
    fps_t0 = stage_t0 = g_ms;
    xb_printf("race: random seed %08x\n", (unsigned)r);
}

static void hud_frame(const carma_hud_t* h) {
    int cars = h->opponents - h->opponents_wasted;
    race_ms = h->race_ms;
    hud.clock_ms = carma_no_time_limit ? race_ms : h->timer_ms > 0 ? (uint32_t)h->timer_ms : 0;
    hud.credits = h->credits;
    hud.laps = (uint16_t)h->lap;
    hud.laps_total = (uint16_t)h->laps;
    hud.peds = (uint16_t)h->peds;
    hud.peds_total = (uint16_t)h->peds_total;
    hud.speed = (uint16_t)(h->speed_mph * 1609 / 1000);
    hud.damage = h->wasted ? 99 : h->damage;
    hud.rivals = (uint8_t)cars; /* the game does not rank them during a race */
    hud.message = g_ms < message_until ? message : cars == 0 && h->opponents ? "OPPONENTS WASTED" : NULL;
    hud.message_until = 0;
    hud.now_ms = g_ms;
    xgio_hud(&hud);
}

static void hud_message(const char* text, int lifetime_ms) {
    unsigned i, n = 0;
    for (i = 0; text[i] != '\0' && n < sizeof(message) - 1; i++) {
        if ((unsigned char)text[i] >= 0x20 && (unsigned char)text[i] < 0x7f) {
            message[n++] = text[i]; /* without the game's font codes (0xF8..0xFF) */
        }
    }
    message[n] = '\0';
    message_until = n != 0 ? g_ms + (uint32_t)(lifetime_ms > 0 ? lifetime_ms : 2000) : 0;
}

static void race_over(int reason) {
    static const char* const results[] = {
        "ALL LAPS DONE", "EVERY PEDESTRIAN KILLED", "ALL OPPONENTS WASTED", "RACE ABANDONED", "OUT OF TIME",
        "DEMO OVER", "YOU WON", "YOU LOST"
    };
    char kills[32], credits[32], took[32];
    const char* lines[5];
    uint32_t t0;
    xgio_input_t in;

    race_running = 0;
    xgio_wait();
    leds_off();
    audio_silence();
    present(); /* as in menu() */
    snprintf(kills, sizeof(kills), "Pedestrians %u/%u", hud.peds, hud.peds_total);
    snprintf(credits, sizeof(credits), "Credits %d", (int)hud.credits);
    lines[0] = reason >= 0 && reason < 8 ? results[reason] : "RACE OVER";
    lines[1] = kills;
    lines[2] = credits;
    snprintf(took, sizeof(took), "%u:%02u at %u.%u fps", (unsigned)(race_ms / 60000), (unsigned)(race_ms / 1000 % 60),
        race_fps10() / 10, race_fps10() % 10);
    lines[3] = took;
    lines[4] = "Click: race again";
    /* a moment, so that a knob pressed in the race's last second does not skip the result */
    for (t0 = g_ms; g_ms - t0 < 1000;) {
        board_kick_watchdog();
        xgio_input(&in, g_ms);
    }
    for (;;) {
        xgio_message_box("RACE OVER", lines, 5, 4);
        board_kick_watchdog();
        xgio_input(&in, g_ms);
        if (in.click) {
            restart();
        }
    }
}

static unsigned seed(void) {
    return g_ms; /* only asked for while loading; the restored generator is stirred below */
}

const carma_plat_t carma_printer_plat = {
    race_starting,
    hud_frame,
    hud_message,
    race_over,
    seed,
    screen_wait,
};

static bool has_touch;

/* First thing in main() (xb_boot.c); only the board's variables exist yet */
void xb_game_board(void) {
    pin_setup(GPIOD, 13, PIN_IN_PU, 0); /* knob pull-ups before anything reads them */
    pin_setup(GPIOD, 12, PIN_IN_PU, 0);
    pin_setup(GPIOG, 3, PIN_IN_PU, 0);
    audio_init();
    lcd_init();
    leds_init();
    has_touch = touch_init();
    xgio_init();
    read_kept();
    if (kept != 0) {
        xgio_interlace((kept & KEPT_STRIPES) != 0);
    }
}

/* Called with the game's RAM restored (xb_boot.c), before the jump into the race. */
void xb_game_start(uint32_t image_end) {
    tHarness_platform* p = &gHarness_platform;

    xb_printf("prusa_carma %s, %s, touch: %s, fans: %s, image %u KB\n", XB_VERSION, board_describe(),
        has_touch ? "GT911" : "none", fans_describe(), (unsigned)((image_end - 0x08020000u) / 1024));
    if (!has_touch) {
        xb_printf("no touchscreen: throttle and brake cannot be used\n");
    }

    p->Renderer_Present = NULL;
    p->Renderer_SetPalette = NULL;
    p->ProcessWindowMessages = P_ProcessWindowMessages;
    p->SetKeyHandler = P_SetKeyHandler;
    p->GetKeyboardState = P_GetKeyboardState;
    p->GetMouseButtons = P_GetMouseButtons;
    p->GetMousePosition = P_GetMousePosition;
    p->DestroyWindow = P_nothing;
    p->SetWindowPos = P_SetWindowPos;
    p->ShowCursor = P_ShowCursor;
    p->Sleep = P_Sleep;
    p->GetTicks = P_GetTicks;
    p->ShowErrorMessage = P_ShowErrorMessage;
    p->CreateWindow_ = P_CreateWindow;
    p->Swap = P_Swap;
    p->PaletteChanged = P_PaletteChanged;
    p->GL_GetProcAddress = NULL;
    p->GetViewport = P_GetViewport;
    carma_platform_changed(); /* BRender's virtual frame buffer keeps copies (allsys.c) */
    carma_plat = &carma_printer_plat;

    if (gCurrent_palette != NULL && gCurrent_palette->pixels != NULL) {
        P_PaletteChanged((br_colour*)gCurrent_palette->pixels);
    }
    clock_offset = now_ms() - carma_snapshot_ticks; /* the game's clock goes on from the snapshot */
    fps_t0 = g_ms;
}
