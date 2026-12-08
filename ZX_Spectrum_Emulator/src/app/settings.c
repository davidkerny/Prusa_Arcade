// Settings on the drive. See settings.h.
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "sound.h"
#include "tape.h"
#include "vfs.h"
#include "video.h"

#define CFG_PATH ZX_DIR "/zxmk4.cfg"

settings_t settings = {
    .model = MODEL_AUTO, .smooth = true, .instant = true, .volume = 7,
    .joy = JM_KEMPSTON, .knob = KNOB_LEFT_RIGHT, .mouse = MOUSE_KEMPSTON, .qwertz = true,
};

void settings_apply(void) {
    input_set_joy_mode((joy_mode_t)settings.joy);
    input_set_knob_mode((knob_mode_t)settings.knob);
    input_set_qwertz(settings.qwertz);
    input_set_mouse_mode((mouse_mode_t)settings.mouse);
    video_set_smooth(settings.smooth);
    tape_set_instant(settings.instant);
    sound_set_volume(settings.volume);
}

static void parse(char *text, bool game_only) {
    for (char *line = strtok(text, "\r\n"); line; line = strtok(0, "\r\n")) {
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = 0;
        const int v = atoi(eq + 1);
        if (!strcmp(line, "joy")) settings.joy = (unsigned char)(v < JM_COUNT ? v : 0);
        else if (!strcmp(line, "knob")) settings.knob = (unsigned char)(v < KNOB_COUNT ? v : 0);
        else if (!strcmp(line, "mouse")) settings.mouse = (unsigned char)(v < MOUSE_COUNT ? v : 0);
        else if (game_only) continue;
        else if (!strcmp(line, "model")) settings.model = (model_pref_t)(v <= 2 ? v : 0);
        else if (!strcmp(line, "smooth")) settings.smooth = v != 0;
        else if (!strcmp(line, "instant")) settings.instant = v != 0;
        else if (!strcmp(line, "qwertz")) settings.qwertz = v != 0;
        else if (!strcmp(line, "volume")) settings.volume = (unsigned char)(v <= 10 ? v : 7);
    }
}

static bool read_file(const char *path, bool game_only) {
    static char buf[512];
    const int32_t n = vfs_load(path, buf, sizeof buf - 1);
    if (n <= 0)
        return false;
    buf[n] = 0;
    parse(buf, game_only);
    return true;
}

static void write_file(const char *path, bool game_only) {
    char buf[256];
    int n;
    if (game_only)
        n = snprintf(buf, sizeof buf, "joy=%d\nknob=%d\nmouse=%d\n", settings.joy, settings.knob, settings.mouse);
    else
        n = snprintf(buf, sizeof buf, "joy=%d\nknob=%d\nmouse=%d\nmodel=%d\nsmooth=%d\ninstant=%d\nvolume=%d\nqwertz=%d\n",
                     settings.joy, settings.knob, settings.mouse, settings.model, settings.smooth,
                     settings.instant, settings.volume, settings.qwertz);
    vfs_mkdir(ZX_DIR);
    const vfs_file_t f = vfs_open(path, true);
    if (f >= 0) {
        vfs_write(f, buf, (uint32_t)n);
        vfs_close(f);
    }
}

void settings_load(void) {
    read_file(CFG_PATH, false);
    settings_apply();
}

void settings_save(void) { write_file(CFG_PATH, false); }

static bool game_cfg_path(char *out, size_t n) {
    const char *g = emu_game_name();
    if (!g[0])
        return false;
    char base[VFS_NAME_MAX];
    snprintf(base, sizeof base, "%s", g);
    char *dot = strrchr(base, '.');
    if (dot)
        *dot = 0;
    snprintf(out, n, "%s/%s.cfg", ZX_SAVE_DIR, base);
    return true;
}

void settings_load_game(void) {
    char p[160];
    // start from the global defaults, then the game's own
    read_file(CFG_PATH, true);
    if (game_cfg_path(p, sizeof p))
        read_file(p, true);
    settings_apply();
}

void settings_save_game(void) {
    char p[160];
    if (!game_cfg_path(p, sizeof p))
        return;
    vfs_mkdir(ZX_SAVE_DIR);
    write_file(p, true);
}
