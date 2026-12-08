// Settings kept on the USB drive: ZX/zxmk4.cfg (global) and ZX/SAVES/<game>.cfg
// (joystick and knob of one game). Plain "key=value" lines.
#pragma once

#include <stdbool.h>

#include "emu.h"

typedef struct {
    model_pref_t model;
    bool smooth;
    bool instant;
    unsigned char volume;  // 0..10
    unsigned char joy;     // joy_mode_t
    unsigned char knob;    // knob_mode_t
    unsigned char mouse;   // mouse_mode_t
    bool qwertz;           // USB keyboard layout: QWERTZ (Czech/German) or QWERTY
} settings_t;

extern settings_t settings;

void settings_load(void);       // global file -> settings, then apply
void settings_save(void);
void settings_apply(void);      // push into input / video / sound / tape
void settings_load_game(void);  // per-game joystick/knob for emu_game_name(), if saved
void settings_save_game(void);
