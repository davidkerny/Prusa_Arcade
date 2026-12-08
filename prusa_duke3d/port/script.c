// prusa_duke3d: scripted test run, shared by the PC host test (port/host_main.c) and the
// ARM run under qemu-arm (port/xb_main.c, cache generator): keys per frame, screenshots.
//
// Script: one line per step, "FRAME KEYS [shot NAME]": from frame FRAME on hold KEYS (names
// joined by '+', '-' for none); "FRAME end" stops the run.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "duke_port.h"
#include "script.h"

#define MAX_STEPS 512
// in memory from script_mem(): the firmware never runs a script and keeps its RAM
static struct step { unsigned frame; uint16_t keys; uint8_t end; char shot[40]; } *steps;
static uint8_t *ppm;
static int nsteps, next_step;
static unsigned frame_no;
static uint16_t keys_now;

static const struct { const char *name; uint16_t bit; } key_names[] = {
    {"CROUCH", XK_CROUCH}, {"JUMP", XK_JUMP}, {"ESC", XK_ESC}, {"CONSOLE", XK_CONSOLE},
    {"DOWN", XK_DOWN}, {"LEFT", XK_LEFT}, {"UP", XK_UP}, {"RIGHT", XK_RIGHT},
    {"FIRE", XK_FIRE}, {"RUN", XK_RUN}, {"ENTER", XK_ENTER}, {"NEXTWEAPON", XK_NEXTWEAPON},
    {"MAP", XK_MAP}, {"USE", XK_USE},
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
        char *w = strtok_r(0, " \t\r", &sw);
        if (w && !strcmp(w, "shot")) {
            char *n = strtok_r(0, " \t\r", &sw);
            snprintf(steps[nsteps].shot, sizeof steps[nsteps].shot, "%s", n ? n : "shot");
        }
        nsteps++;
    }
}

uint16_t script_keys(void) { return keys_now; }
unsigned script_frame_no(void) { return frame_no; }

static void shot(const char *name, const uint8_t *fb, const uint8_t *pal)
{
    int n = snprintf((char *)ppm, 16, "P6\n320 240\n255\n");
    uint8_t *d = ppm + n;
    for (int i = 0; i < 320 * 240; i++) {
        const uint8_t *c = pal + 4 * fb[i];
        *d++ = (uint8_t)(c[2] << 2 | c[2] >> 4);
        *d++ = (uint8_t)(c[1] << 2 | c[1] >> 4);
        *d++ = (uint8_t)(c[0] << 2 | c[0] >> 4);
    }
    char file[64];
    snprintf(file, sizeof file, "%05u-%s.ppm", frame_no, name);
    script_write_file(file, ppm, (uint32_t)(d - ppm));
}

int script_frame(const uint8_t *fb, const uint8_t *pal)
{
    frame_no++;
    while (next_step < nsteps && steps[next_step].frame <= frame_no) {
        keys_now = steps[next_step].keys;
        if (steps[next_step].shot[0]) shot(steps[next_step].shot, fb, pal);
        if (steps[next_step].end) return 1;
        next_step++;
    }
    return 0;
}
