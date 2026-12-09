// prusa_duke3d: scripted test run, shared by the PC host test (port/host_main.c) and the
// ARM run under qemu-arm (port/xb_main.c, cache generator): keys per frame, screenshots.
//
// Script: one line per step, "FRAME KEYS [shot NAME] [cmd COMMAND] [turn N] [ang A] [weapon W]":
// from frame FRAME on hold KEYS (names joined by '+', '-' for none) and turn the knob N per frame
// (65536 = 360 degrees, + = left, as platform/xbuddy/input.c); ang, weapon: the player's angle
// (0-2047) / weapon (0 = kick, 1 = pistol, ...) must be A / W when the step starts, else the run
// fails. "FRAME end" stops the run. Commands:
//   eol   end the level, as its exit button
//   die   the player's health to 0
//   give  a shotgun with 10 shells, as its pickup
//   tour  visit every sector of the level, 4 views each (god mode), log the pack blocks each
//         view inflates, a screenshot of one view in TOUR_SHOT_EVERY; ends the run when done
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "duke_port.h"
#include "script.h"

#ifdef XB_HOST
#define xb_printf printf
#else
int xb_printf(const char *fmt, ...); // port/xb_main.c: the log (stdout under qemu)
#endif

#define MAX_STEPS 512
#define TOUR_SHOT_EVERY 16
// in memory from script_mem(): the firmware never runs a script and keeps its RAM
static struct step { unsigned frame; int32_t turn; int16_t ang; uint16_t keys; uint8_t end; int8_t weapon; char shot[40], cmd[8]; } *steps;
static uint8_t *ppm;
static int nsteps, next_step;
static unsigned frame_no;
static uint16_t keys_now;
static int32_t turn_now;

static const struct { const char *name; uint16_t bit; } key_names[] = {
    {"CROUCH", XK_CROUCH}, {"JUMP", XK_JUMP}, {"ESC", XK_ESC}, {"CONSOLE", XK_CONSOLE},
    {"DOWN", XK_DOWN}, {"LEFT", XK_LEFT}, {"UP", XK_UP}, {"RIGHT", XK_RIGHT},
    {"FIRE", XK_FIRE}, {"RUN", XK_RUN}, {"ENTER", XK_ENTER}, {"INVNEXT", XK_INVNEXT},
    {"MAP", XK_MAP}, {"USE", XK_USE}, {"NEXTWEAPON", XK_NEXTWEAPON}, {"PREVWEAPON", XK_PREVWEAPON},
};

void script_load(char *text)
{
    char *sl, *line;
    steps = script_mem(MAX_STEPS * sizeof *steps);
    ppm = script_mem(15 + 320 * 240 * 3);
    memset(steps, 0, MAX_STEPS * sizeof *steps);
    for (line = strtok_r(text, "\n", &sl); line; line = strtok_r(0, "\n", &sl)) {
        char *sw, *s = strtok_r(line, " \t\r", &sw);
        if (!s || *s == '#') continue;
        if (nsteps == MAX_STEPS) xb_error("script too long");
        steps[nsteps].frame = (unsigned)strtoul(s, 0, 10);
        steps[nsteps].ang = -1;
        steps[nsteps].weapon = -1;
        char *k = strtok_r(0, " \t\r", &sw);
        if (!k) xb_error("script: no keys");
        if (!strcmp(k, "end")) steps[nsteps].end = 1;
        else if (strcmp(k, "-"))
            for (char *sk, *t = strtok_r(k, "+", &sk); t; t = strtok_r(0, "+", &sk)) {
                unsigned i = 0;
                while (i < sizeof key_names / sizeof key_names[0] && strcmp(t, key_names[i].name)) i++;
                if (i == sizeof key_names / sizeof key_names[0]) xb_error("script: unknown key");
                steps[nsteps].keys |= key_names[i].bit;
            }
        for (char *w; (w = strtok_r(0, " \t\r", &sw));) {
            char *n = strtok_r(0, " \t\r", &sw);
            if (!strcmp(w, "shot"))
                snprintf(steps[nsteps].shot, sizeof steps[nsteps].shot, "%s", n ? n : "shot");
            else if (!strcmp(w, "cmd") && n && (!strcmp(n, "eol") || !strcmp(n, "tour") || !strcmp(n, "die") || !strcmp(n, "give")))
                snprintf(steps[nsteps].cmd, sizeof steps[nsteps].cmd, "%s", n);
            else if (!strcmp(w, "turn") && n)
                steps[nsteps].turn = (int32_t)strtol(n, 0, 10);
            else if (!strcmp(w, "ang") && n && strtol(n, 0, 10) >= 0 && strtol(n, 0, 10) < 2048)
                steps[nsteps].ang = (int16_t)strtol(n, 0, 10);
            else if (!strcmp(w, "weapon") && n && strtol(n, 0, 10) >= 0 && strtol(n, 0, 10) < 12)
                steps[nsteps].weapon = (int8_t)strtol(n, 0, 10);
            else
                xb_error("script: bad step");
        }
        nsteps++;
    }
}

uint16_t script_keys(void) { return keys_now; }
int32_t script_turn(void) { return turn_now; }
unsigned script_frame_no(void) { return frame_no; }

static void shot(const char *name, const uint8_t *fb, const uint8_t *pal)
{
    int n = snprintf((char *)ppm, 16, "P6\n320 240\n255\n");
    uint8_t *d = ppm + n;
    for (int i = 0; i < 320 * 240; i++) {
        const uint8_t *c = pal + 3 * fb[i];
        *d++ = (uint8_t)(c[0] | c[0] >> 6);
        *d++ = (uint8_t)(c[1] | c[1] >> 6);
        *d++ = (uint8_t)(c[2] | c[2] >> 6);
    }
    char file[64];
    snprintf(file, sizeof file, "%05u-%s.ppm", frame_no, name);
    script_write_file(file, ppm, (uint32_t)(d - ppm));
}

// The tour: each view is shown twice (the move, then in place) and the second frame measured.
static struct {
    int on, sect, view, wait, views, skipped, worst_sect, worst_view;
    uint32_t inflates, worst, total;
} tour;

static int tour_frame(const uint8_t *fb, const uint8_t *pal) // 1: done
{
    const uint32_t inf = xb_test_inflates(), d = inf - tour.inflates; // during the frame just shown
    tour.inflates = inf;
    if (tour.wait && --tour.wait) return 0;
    if (tour.view >= 0) {
        xb_printf("tour: sector %d view %d: %u inflates\n", tour.sect, tour.view, (unsigned)d);
        if (d > tour.worst) {
            tour.worst = d;
            tour.worst_sect = tour.sect;
            tour.worst_view = tour.view;
        }
        tour.total += d;
        if (tour.views++ % TOUR_SHOT_EVERY == 0) {
            char name[24];
            snprintf(name, sizeof name, "tour-s%03d-v%d", tour.sect, tour.view);
            shot(name, fb, pal);
        }
        if (++tour.view == 4) {
            tour.view = 0;
            tour.sect++;
        }
    } else
        tour.view = 0;
    const int n = xb_test_sectors();
    while (tour.sect < n && !xb_test_place(tour.sect, tour.view * 512)) {
        tour.skipped++;
        tour.sect++;
        tour.view = 0;
    }
    if (tour.sect < n) {
        tour.wait = 2;
        return 0;
    }
    xb_printf("tour: %d views in %d sectors (%d sectors without room), %u inflates per view on average, "
              "%u at most (sector %d view %d)\n",
              tour.views, n - tour.skipped, tour.skipped, (unsigned)(tour.views ? tour.total / tour.views : 0),
              (unsigned)tour.worst, tour.worst_sect, tour.worst_view);
    return 1;
}

static void check(const char *what, int got, int want) // a step's ang / weapon
{
    xb_printf("script: %s %d at frame %u\n", what, got, frame_no);
    if (got != want) {
        char m[64];
        snprintf(m, sizeof m, "script: %s %d, expected %d", what, got, want);
        xb_error(m);
    }
}

int script_frame(const uint8_t *fb, const uint8_t *pal)
{
    frame_no++;
    if (tour.on && tour_frame(fb, pal)) return 1;
    while (next_step < nsteps && steps[next_step].frame <= frame_no) {
        keys_now = steps[next_step].keys;
        turn_now = steps[next_step].turn;
        if (steps[next_step].ang >= 0) check("angle", xb_test_angle(), steps[next_step].ang);
        if (steps[next_step].weapon >= 0) check("weapon", xb_test_weapon(), steps[next_step].weapon);
        if (steps[next_step].shot[0]) shot(steps[next_step].shot, fb, pal);
        if (!strcmp(steps[next_step].cmd, "eol")) xb_test_end_level();
        if (!strcmp(steps[next_step].cmd, "die")) xb_test_die();
        if (!strcmp(steps[next_step].cmd, "give")) xb_test_give();
        if (!strcmp(steps[next_step].cmd, "tour") && !tour.on) {
            if (!xb_test_sectors()) xb_error("script: tour outside a game");
            tour.on = 1;
            tour.view = -1;
            tour.inflates = xb_test_inflates();
        }
        if (steps[next_step].end) return 1;
        next_step++;
    }
    return 0;
}
