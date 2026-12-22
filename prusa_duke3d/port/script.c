// prusa_duke3d: scripted test run, shared by the PC host test (port/host_main.c) and the
// ARM run under qemu-arm (port/xb_main.c, cache generator): keys per frame, screenshots.
//
// Script: one line per step, "FRAME KEYS [shot NAME] [cmd COMMAND] [turn N] [mouse M] [kbd K]
// [ang A] [weapon W] [ammo N] [air 0|1] [menu 0|1] [rgb C]": from frame FRAME on hold KEYS (names
// joined by '+', '-' for none: the knob's and touch zones' keys, UP = the touch forward zone, so a
// double tap jumps) and turn the knob N per frame (65536 = 360 degrees, + = left, as
// platform/xbuddy/input.c). mouse DX,DY,WHEEL,BUTTONS and kbd MODS[,KEY...] (hex HID codes) send
// one USB report each (port/controls.c); a mouse's buttons stay down until its next report, a
// keyboard's keys too. Checks, when the step starts (else the run fails): ang = the player's
// angle (0-2047), weapon (0 = kick, 1 = pistol, ...), ammo of that weapon, air = in the air
// (jumping, falling), menu = a menu shown, rgb X,Y,RRGGBB = the picture's pixel X,Y as the
// display shows it (6 bits per colour count). "FRAME end" stops the run. Commands:
//   eol   end the level, as its exit button
//   die   the player's health to 0
//   give  a shotgun with 10 shells, as its pickup
//   tour  visit every sector of the level, 4 views each (god mode), log the pack blocks each
//         view inflates, a screenshot of one view in TOUR_SHOT_EVERY; ends the run when done
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "controls.h"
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
static struct step {
    unsigned frame;
    int32_t turn, rgb, pixel;
    int16_t ang, ammo, mouse[4];
    uint16_t keys;
    uint8_t end, has_mouse, has_kbd, kbd[7];
    int8_t weapon, air, menu;
    char shot[40], cmd[8];
} *steps;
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
        steps[nsteps].ang = steps[nsteps].ammo = -1;
        steps[nsteps].weapon = steps[nsteps].air = steps[nsteps].menu = -1;
        steps[nsteps].rgb = -1;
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
            else if (!strcmp(w, "ammo") && n && strtol(n, 0, 10) >= 0 && strtol(n, 0, 10) < 1000)
                steps[nsteps].ammo = (int16_t)strtol(n, 0, 10);
            else if ((!strcmp(w, "air") || !strcmp(w, "menu")) && n && (!strcmp(n, "0") || !strcmp(n, "1")))
                *(w[0] == 'a' ? &steps[nsteps].air : &steps[nsteps].menu) = (int8_t)(n[0] - '0');
            else if (!strcmp(w, "rgb") && n) {
                char *e = n;
                const long x = strtol(e, &e, 10), y = *e == ',' ? strtol(e + 1, &e, 10) : -1;
                const long c = *e == ',' ? strtol(e + 1, &e, 16) : -1;
                if (*e || x < 0 || x > 319 || y < 0 || y > 239 || c < 0 || c > 0xFFFFFF) xb_error("script: rgb X,Y,RRGGBB");
                steps[nsteps].pixel = (int32_t)(320 * y + x);
                steps[nsteps].rgb = (int32_t)c;
            } else if (!strcmp(w, "mouse") && n) {
                char *e = n;
                for (int i = 0; i < 4; i++) {
                    steps[nsteps].mouse[i] = (int16_t)strtol(e, &e, 10);
                    if (*e != (i < 3 ? ',' : 0)) xb_error("script: mouse DX,DY,WHEEL,BUTTONS");
                    e += i < 3;
                }
                steps[nsteps].has_mouse = 1;
            } else if (!strcmp(w, "kbd") && n) {
                char *e = n;
                for (int i = 0; i < 7 && *e; i++) {
                    steps[nsteps].kbd[i] = (uint8_t)strtoul(e, &e, 16);
                    if (*e == ',') e++;
                    else if (*e) xb_error("script: kbd MODS,KEY,...");
                }
                steps[nsteps].has_kbd = 1;
            } else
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
    xb_lcd_pixels(d, fb, pal, 320 * 240); // the bytes the printer sends: B, G, R
    for (int i = 0; i < 320 * 240; i++, d += 3) { // the file, as the display shows them: R, G, B
        const uint8_t b = d[0];
        d[0] = (uint8_t)(d[2] | d[2] >> 6);
        d[1] = (uint8_t)(d[1] | d[1] >> 6);
        d[2] = (uint8_t)(b | b >> 6);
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

static void check(const char *what, int got, int want) // a step's checks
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
        if (steps[next_step].ammo >= 0) check("ammo", xb_test_ammo(), steps[next_step].ammo);
        if (steps[next_step].air >= 0) check("air", xb_test_air(), steps[next_step].air);
        if (steps[next_step].menu >= 0) check("menu", xb_in_menu() != 0, steps[next_step].menu);
        if (steps[next_step].rgb >= 0) {
            const int32_t rgb = steps[next_step].rgb;
            uint8_t c[3]; // B, G, R
            xb_lcd_pixels(c, fb + steps[next_step].pixel, pal, 1);
            check("red", c[2], rgb >> 16 & 0xFC);
            check("green", c[1], rgb >> 8 & 0xFC);
            check("blue", c[0], rgb & 0xFC);
        }
        if (steps[next_step].has_mouse) {
            const int16_t *m = steps[next_step].mouse;
            controls_mouse((uint8_t)m[3], m[0], m[1], m[2]);
        }
        if (steps[next_step].has_kbd) controls_keyboard(steps[next_step].kbd[0], steps[next_step].kbd + 1);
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
