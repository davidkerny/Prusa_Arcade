// PC build: the platform functions of the app (plat.h) with a virtual clock and a script
// player, so the whole firmware loop (browser, menu, game) runs on a PC:
//
//   zxhost ROOT app SCRIPT...
//     wait MS            let time pass
//     key NAME           tap a USB keyboard key (a-z, 0-9, enter, esc, space, up, down,
//                        left, right, f1-f4, bksp, tab, pgup, pgdn)
//     hold NAME MS       hold it for MS milliseconds
//     knob N             turn the knob N detents (negative = back)
//     click / long       short / long (1.5 s) press of the knob button
//     tap X Y            touch the display
//     shot FILE.ppm      save the display
//     end                exit
//
// Each plat_poll() is one millisecond; the speaker eats 31.25 samples per millisecond.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "input.h"
#include "plat.h"
#include "sound.h"

static uint32_t vt;            // virtual milliseconds
static char **script;
static int script_n, script_i;
static uint32_t busy_until;    // next action not before this
static uint32_t release_at;    // pending key release
static uint8_t knob_hold_until_set;
static bool knob_pressed_now;
static uint32_t knob_release_at;
static uint32_t touch_release_at;
static int16_t touch_x, touch_y;
static bool touch_on;

void host_script(char **argv, int n) {
    script = argv;
    script_n = n;
}

uint32_t plat_ms(void) { return vt; }
bool plat_drive_ready(void) { return true; }
const char *plat_usb_info(void) { return "disk klav. (PC)"; }
void plat_leds(uint8_t r, uint8_t g, uint8_t b) { (void)r; (void)g; (void)b; }

void plat_quit(void) {
    printf("plat_quit at %u ms\n", vt);
    exit(0);
}

static uint8_t usage(const char *n) {
    static const struct { const char *n; uint8_t u; } t[] = {
        { "enter", 0x28 }, { "esc", 0x29 }, { "bksp", 0x2A }, { "tab", 0x2B }, { "space", 0x2C },
        { "right", 0x4F }, { "left", 0x50 }, { "down", 0x51 }, { "up", 0x52 },
        { "f1", 0x3A }, { "f2", 0x3B }, { "f3", 0x3C }, { "f4", 0x3D }, { "pgup", 0x4B }, { "pgdn", 0x4E },
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcmp(n, t[i].n))
            return t[i].u;
    if (strlen(n) == 1 && n[0] >= 'a' && n[0] <= 'z')
        return (uint8_t)(0x04 + n[0] - 'a');
    if (strlen(n) == 1 && n[0] >= '1' && n[0] <= '9')
        return (uint8_t)(0x1E + n[0] - '1');
    if (!strcmp(n, "0"))
        return 0x27;
    fprintf(stderr, "unknown key %s\n", n);
    exit(2);
}

static void kbd(uint8_t u) {
    const uint8_t keys[6] = { u, 0, 0, 0, 0, 0 };
    input_kbd_report(0, keys);
}

static const char *arg(void) {
    if (script_i >= script_n) {
        fprintf(stderr, "script: missing argument\n");
        exit(2);
    }
    return script[script_i++];
}

static void step_script(void) {
    if (!script || vt < busy_until)
        return;
    if (script_i >= script_n) {
        printf("script done at %u ms\n", vt);
        exit(0);
    }
    const char *c = script[script_i++];
    if (!strcmp(c, "wait")) {
        busy_until = vt + (uint32_t)atoi(arg());
    } else if (!strcmp(c, "key") || !strcmp(c, "hold")) {
        const bool hold = c[0] == 'h';
        kbd(usage(arg()));
        const uint32_t ms = hold ? (uint32_t)atoi(arg()) : 80;
        release_at = vt + ms;
        busy_until = vt + ms + 80;
    } else if (!strcmp(c, "knob")) {
        input_knob((int8_t)atoi(arg()), knob_pressed_now);
        busy_until = vt + 80;
    } else if (!strcmp(c, "click") || !strcmp(c, "long")) {
        knob_pressed_now = true;
        knob_release_at = vt + (c[0] == 'c' ? 100 : 1500);
        busy_until = knob_release_at + 100;
    } else if (!strcmp(c, "tap")) {
        touch_x = (int16_t)atoi(arg());
        touch_y = (int16_t)atoi(arg());
        touch_on = true;
        input_touch(1, &touch_x, &touch_y);
        touch_release_at = vt + 100;
        busy_until = vt + 200;
    } else if (!strcmp(c, "shot")) {
        host_shot(arg());
    } else if (!strcmp(c, "end")) {
        printf("script end at %u ms\n", vt);
        exit(0);
    } else {
        fprintf(stderr, "script: unknown command %s\n", c);
        exit(2);
    }
    (void)knob_hold_until_set;
}

void plat_poll(void) {
    vt++;
    // the speaker: 31.25 samples per ms
    static uint32_t acc;
    acc += 3125;
    uint8_t tmp[64];
    sound_pop(tmp, acc / 100);
    acc %= 100;

    host_video_drain();

    if (release_at && vt >= release_at) {
        release_at = 0;
        kbd(0);
    }
    if (knob_pressed_now && vt >= knob_release_at)
        knob_pressed_now = false;
    if (vt % 5 == 0)
        input_knob(0, knob_pressed_now);
    if (touch_on && vt >= touch_release_at) {
        touch_on = false;
        input_touch(0, 0, 0);
    }
    step_script();
    if (vt > 30u * 60u * 1000u) {
        fprintf(stderr, "script timeout\n");
        exit(1);
    }
}

void plat_log_tail(char *out, unsigned lines, unsigned size) { (void)lines; if (size) out[0] = 0; }
