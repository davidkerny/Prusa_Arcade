// Menus. See ui.h.
//
// Everything is drawn with lcd_fill() / lcd_text() (5x7 font at 2x = 12x16 pixels per
// character, 40 characters per row). The texts are Czech without diacritics: the font is
// plain ASCII.
#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "emu.h"
#include "input.h"
#include "lcd.h"
#include "plat.h"
#include "settings.h"
#include "sound.h"
#include "tape.h"
#include "vfs.h"
#include "video.h"

#define W 480
#define H 320
#define HEAD_H 28
#define FOOT_H 22
#define ROW_H 24
#define LIST_Y HEAD_H
#define ROWS ((H - HEAD_H - FOOT_H) / ROW_H) // 11
#define CHARS 38

// ---------------------------------------------------------------------------
// Basics
// ---------------------------------------------------------------------------

static void text_fit(char *dst, const char *src, unsigned max) {
    const size_t n = strlen(src);
    if (n <= max) {
        memcpy(dst, src, n + 1);
        return;
    }
    // keep the end (the extension and version numbers are there)
    const unsigned head = max - 3 - 8;
    memcpy(dst, src, head);
    memcpy(dst + head, "...", 3);
    memcpy(dst + head + 3, src + n - 8, 9);
}

void ui_header(const char *title) {
    lcd_fill(0, 0, W, HEAD_H, UI_HEAD);
    // the Spectrum's rainbow stripes in the corner
    static const uint32_t stripes[4] = { 0xD70000, 0xD7D700, 0x00D700, 0x00D7D7 };
    for (int i = 0; i < 4; i++)
        lcd_fill((uint16_t)(W - 80 + i * 16), 0, 12, HEAD_H, stripes[i]);
    char t[34];
    text_fit(t, title, 32);
    lcd_text(8, 6, t, 0xFFFFFF, UI_HEAD, 2);
}

void ui_footer(const char *text) {
    lcd_fill(0, H - FOOT_H, W, FOOT_H, 0x202020);
    lcd_text(6, H - FOOT_H + 7, text, UI_DIM, 0x202020, 1);
}

static void body_clear(void) { lcd_fill(0, HEAD_H, W, H - HEAD_H - FOOT_H, UI_BG); }

// Multi-line text in the body, '\n' separated, wrapped at 38 characters.
static void body_text(const char *text, uint32_t colour) {
    char line[CHARS + 1];
    int y = HEAD_H + 10;
    const char *p = text;
    while (*p && y < H - FOOT_H - 16) {
        unsigned n = 0;
        while (p[n] && p[n] != '\n' && n < CHARS)
            n++;
        if (p[n] && p[n] != '\n' && n == CHARS) {
            // wrap at the last space
            unsigned s = n;
            while (s > 0 && p[s] != ' ')
                s--;
            if (s > 10)
                n = s;
        }
        memcpy(line, p, n);
        line[n] = 0;
        lcd_text(12, (uint16_t)y, line, colour, UI_BG, 2);
        y += 20;
        p += n;
        if (*p == '\n' || *p == ' ')
            p++;
    }
}

void ui_message(const char *title, const char *text, uint32_t colour) {
    ui_header(title);
    body_clear();
    body_text(text, colour);
    ui_footer("");
}

void ui_alert(const char *title, const char *text) {
    ui_header(title);
    body_clear();
    body_text(text, UI_FG);
    ui_footer("Pokracovat: klik / Enter / dotyk");
    input_set_ui_mode(true);
    for (;;) {
        plat_poll();
        ui_event_t e;
        while (input_event(&e))
            if (e.type == EV_OK || e.type == EV_BACK || e.type == EV_TAP || e.type == EV_MENU)
                return;
    }
}

void ui_help(void) {
    ui_alert("Ovladani",
             "Knoflik: otacet = joystick, klik =\n"
             "fire, drzet 1 s = menu.\n"
             "Dotyk: leva pulka = smer (tahnout),\n"
             "prava pulka = fire. Roh vpravo\n"
             "nahore = menu, vlevo nahore =\n"
             "klavesnice Spectra na displeji.\n"
             "USB klavesnice: Esc/F1 menu, F2 ulozit,\n"
             "F3 nahrat, F4 klavesnice, sipky +\n"
             "prav. Ctrl = joystick, Shift = CAPS,\n"
             "lev. Ctrl/Alt = SYMBOL SHIFT.");
}

// ---------------------------------------------------------------------------
// List widget
// ---------------------------------------------------------------------------

typedef struct list list_t;
struct list {
    int count, sel, top;
    // label: text on the left, tag on the right (may be empty), colour of the text
    void (*label)(list_t *l, int i, char *text, char *tag, uint32_t *colour);
    // left/right on an item: true = changed (redraw it)
    bool (*adjust)(list_t *l, int i, int dir);
};

static void list_row(list_t *l, int row) {
    const int i = l->top + row;
    const uint16_t y = (uint16_t)(LIST_Y + row * ROW_H);
    const bool sel = i == l->sel;
    const uint32_t bg = sel ? UI_SEL : UI_BG;
    lcd_fill(0, y, W, ROW_H, bg);
    if (i >= l->count)
        return;
    char text[96], tag[24], fit[CHARS + 1];
    uint32_t colour = UI_FG;
    text[0] = tag[0] = 0;
    l->label(l, i, text, tag, &colour);
    const unsigned tag_chars = (unsigned)strlen(tag);
    const unsigned room = tag_chars ? CHARS - 1 - tag_chars : CHARS;
    text_fit(fit, text, room);
    lcd_text(8, (uint16_t)(y + 4), fit, sel ? UI_SEL_FG : colour, bg, 2);
    if (tag_chars)
        lcd_text((uint16_t)(W - 8 - tag_chars * 12), (uint16_t)(y + 4), tag, sel ? UI_SEL_FG : UI_DIM, bg, 2);
}

static void list_draw_all(list_t *l) {
    for (int r = 0; r < ROWS; r++)
        list_row(l, r);
    // the few rows between the list and the footer
    const uint16_t y = (uint16_t)(LIST_Y + ROWS * ROW_H);
    if (y < H - FOOT_H)
        lcd_fill(0, y, W, (uint16_t)(H - FOOT_H - y), UI_BG);
}

static void list_scroll_to_sel(list_t *l, bool *full) {
    if (l->sel < l->top) {
        l->top = l->sel;
        *full = true;
    } else if (l->sel >= l->top + ROWS) {
        l->top = l->sel - ROWS + 1;
        *full = true;
    }
}

// Runs the list until an item is chosen (returns its index) or back (-1).
static int list_run(list_t *l) {
    list_draw_all(l);
    input_set_ui_mode(true);
    for (;;) {
        plat_poll();
        ui_event_t e;
        while (input_event(&e)) {
            const int old = l->sel;
            bool full = false;
            switch (e.type) {
            case EV_UP: if (l->sel > 0) l->sel--; else l->sel = l->count - 1; break;
            case EV_DOWN: if (l->sel < l->count - 1) l->sel++; else l->sel = 0; break;
            case EV_PGUP: l->sel = l->sel > ROWS ? l->sel - ROWS : 0; break;
            case EV_PGDN: l->sel = l->sel + ROWS < l->count ? l->sel + ROWS : l->count - 1; break;
            case EV_LEFT:
            case EV_RIGHT:
                if (l->adjust && l->adjust(l, l->sel, e.type == EV_RIGHT ? 1 : -1))
                    list_row(l, l->sel - l->top);
                else if (e.type == EV_LEFT && !l->adjust)
                    return -1; // in the browser: left = folder up
                break;
            case EV_OK:
                if (l->count > 0)
                    return l->sel;
                break;
            case EV_BACK:
            case EV_MENU:
                return -1;
            case EV_CHAR:
                for (int k = 1; k <= l->count; k++) {
                    const int i = (l->sel + k) % l->count;
                    char text[96], tag[24];
                    uint32_t c;
                    text[0] = tag[0] = 0;
                    l->label(l, i, text, tag, &c);
                    char f = text[0];
                    if (f >= 'A' && f <= 'Z')
                        f = (char)(f - 'A' + 'a');
                    if (f == e.ch) {
                        l->sel = i;
                        break;
                    }
                }
                break;
            case EV_TAP:
                if (e.y < HEAD_H) {
                    return -1;
                } else if (e.y >= H - FOOT_H) {
                    if (e.x < W / 3) l->sel = l->sel > ROWS ? l->sel - ROWS : 0;
                    else if (e.x >= 2 * W / 3) l->sel = l->sel + ROWS < l->count ? l->sel + ROWS : l->count - 1;
                    else return -1;
                } else {
                    const int i = l->top + (e.y - LIST_Y) / ROW_H;
                    if (i < l->count) {
                        l->sel = i;
                        // value items: tap on the right third changes the value
                        if (l->adjust && e.x >= 2 * W / 3) {
                            if (l->adjust(l, i, 1)) {
                                if (old != i) list_row(l, old - l->top);
                                list_row(l, i - l->top);
                            }
                            continue;
                        }
                        return i;
                    }
                }
                break;
            default: break;
            }
            if (l->count == 0)
                continue;
            list_scroll_to_sel(l, &full);
            if (full) {
                list_draw_all(l);
            } else if (old != l->sel) {
                if (old >= l->top && old < l->top + ROWS)
                    list_row(l, old - l->top);
                list_row(l, l->sel - l->top);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Waiting for the drive
// ---------------------------------------------------------------------------

void ui_wait_for_drive(void) {
    if (plat_drive_ready())
        return;
    ui_message("ZX Spectrum pro Prusa MK4",
               "Zasunte USB disk s hrami.\n\n"
               "Hry (.tap .tzx .z80 .sna) dejte do\n"
               "slozky ZX, ROM Spectra do ZX/ROM\n"
               "(48.rom, 128-0.rom, 128-1.rom).\n\n"
               "Klavesnici, mys a disk lze pripojit\n"
               "pres USB hub (nejlepe napajeny).",
               UI_FG);
    input_set_ui_mode(true);
    uint32_t info_ms = 0;
    while (!plat_drive_ready()) {
        plat_poll();
        if (plat_ms() - info_ms > 500) { // live USB status (diagnostics)
            info_ms = plat_ms();
            char foot[96];
            snprintf(foot, sizeof foot, "%s | drzet knoflik 1 s: konec", plat_usb_info());
            ui_footer(foot);
            static char log[700]; // USB log (diagnostics), small font under the text
            plat_log_tail(log, 12, sizeof log);
            if (log[0]) {
                lcd_fill(0, 196, W, (uint16_t)(H - FOOT_H - 196), UI_BG);
                lcd_text(4, 196, log, UI_DIM, UI_BG, 1);
            }
        }
        ui_event_t e;
        while (input_event(&e))
            if (e.type == EV_BACK)
                plat_quit();
    }
}

// ---------------------------------------------------------------------------
// File browser
// ---------------------------------------------------------------------------

#define MAX_ENTRIES 400
#define POOL 14000

static char pool[POOL];
static uint16_t ent_off[MAX_ENTRIES];
static uint8_t ent_dir[MAX_ENTRIES];
static int ent_n;
static char cur_dir[160] = ZX_DIR;
static bool truncated;

static int ci_cmp(const char *a, const char *b) {
    for (;; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y || !x)
            return (unsigned char)x - (unsigned char)y;
    }
}

static int ent_cmp(int i, int j) {
    if (ent_dir[i] != ent_dir[j])
        return ent_dir[i] ? -1 : 1;
    return ci_cmp(pool + ent_off[i], pool + ent_off[j]);
}

static bool read_dir(void) {
    ent_n = 0;
    truncated = false;
    unsigned used = 0;
    if (!vfs_opendir(cur_dir))
        return false;
    vfs_dirent_t d;
    while (vfs_readdir(&d)) {
        if (!d.is_dir && !emu_is_game_file(d.name))
            continue;
        if (d.is_dir && (!strcmp(d.name, "SAVES") || !strcmp(d.name, "ROM") || d.name[0] == '.'
                         || !strcmp(d.name, "System Volume Information")))
            continue;
        const size_t len = strlen(d.name) + 1;
        if (ent_n >= MAX_ENTRIES || used + len > POOL) {
            truncated = true;
            break;
        }
        memcpy(pool + used, d.name, len);
        ent_off[ent_n] = (uint16_t)used;
        ent_dir[ent_n] = d.is_dir;
        used += (unsigned)len;
        ent_n++;
    }
    vfs_closedir();
    // insertion sort (a few hundred entries)
    for (int i = 1; i < ent_n; i++) {
        for (int j = i; j > 0 && ent_cmp(j - 1, j) > 0; j--) {
            const uint16_t o = ent_off[j];
            ent_off[j] = ent_off[j - 1];
            ent_off[j - 1] = o;
            const uint8_t dd = ent_dir[j];
            ent_dir[j] = ent_dir[j - 1];
            ent_dir[j - 1] = dd;
        }
    }
    return true;
}

static bool at_root(void) { return cur_dir[0] == 0 || !strcmp(cur_dir, "/"); }

static void go_up(void) {
    char *s = strrchr(cur_dir, '/');
    if (s && s != cur_dir)
        *s = 0;
    else
        strcpy(cur_dir, "/");
}

static void browse_label(list_t *l, int i, char *text, char *tag, uint32_t *colour) {
    (void)l;
    const bool up = !at_root();
    if (up && i == 0) {
        strcpy(text, ".. (o slozku vys)");
        *colour = UI_WARN;
        return;
    }
    const int k = i - (up ? 1 : 0);
    const char *name = pool + ent_off[k];
    if (ent_dir[k]) {
        snprintf(text, 96, "%s/", name);
        *colour = UI_WARN;
        return;
    }
    const char *dot = strrchr(name, '.');
    const size_t base = dot ? (size_t)(dot - name) : strlen(name);
    snprintf(text, 96, "%.*s", (int)base, name);
    if (dot)
        for (int c = 0; dot[1 + c] && c < 3; c++) {
            char ch = dot[1 + c];
            if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
            tag[c] = ch;
            tag[c + 1] = 0;
        }
    *colour = UI_FG;
}

bool ui_browse(char *out, unsigned out_size) {
    static int remembered_sel;
    // start in /ZX if it exists, else the root
    if (!vfs_opendir(cur_dir)) {
        strcpy(cur_dir, ZX_DIR);
        if (!vfs_opendir(cur_dir))
            strcpy(cur_dir, "/");
        else
            vfs_closedir();
    } else {
        vfs_closedir();
    }
    for (;;) {
        ui_wait_for_drive();
        char title[64];
        snprintf(title, sizeof title, "Hry: %s", at_root() ? "/" : cur_dir);
        ui_header(title);
        if (!read_dir()) {
            ui_message("USB disk", "Slozku nejde precist.", UI_ERR);
            strcpy(cur_dir, "/");
            plat_poll();
            continue;
        }
        char foot[80];
        snprintf(foot, sizeof foot, "%s%s | dotyk dole: < strana | zpet | strana >",
                 plat_usb_info(), truncated ? " | (seznam zkracen)" : "");
        ui_footer(foot);
        list_t l = { .count = ent_n + (at_root() ? 0 : 1), .sel = remembered_sel, .label = browse_label };
        if (l.sel >= l.count)
            l.sel = 0;
        l.top = l.sel >= ROWS ? l.sel - ROWS / 2 : 0;
        if (l.count == 0) {
            body_clear();
            body_text("Zadne hry v teto slozce.\n\nNakopirujte soubory .tap .tzx .z80\nnebo .sna do slozky ZX na USB disku.", UI_FG);
        }
        const int r = list_run(&l);
        remembered_sel = l.sel;
        if (!plat_drive_ready())
            continue;
        if (r < 0) {
            if (!at_root()) {
                go_up();
                remembered_sel = 0;
                continue;
            }
            return false;
        }
        if (!at_root() && r == 0) {
            go_up();
            remembered_sel = 0;
            continue;
        }
        const int k = r - (at_root() ? 0 : 1);
        const char *name = pool + ent_off[k];
        char path[160];
        snprintf(path, sizeof path, "%s/%s", at_root() ? "" : cur_dir, name);
        if (ent_dir[k]) {
            snprintf(cur_dir, sizeof cur_dir, "%s", path);
            remembered_sel = 0;
            continue;
        }
        snprintf(out, out_size, "%s", path);
        return true;
    }
}

// ---------------------------------------------------------------------------
// In-game menu
// ---------------------------------------------------------------------------

enum {
    M_RESUME, M_SAVE, M_LOAD, M_JOY, M_KNOB, M_MOUSE, M_OSK, M_LAYOUT, M_VOLUME, M_SMOOTH, M_INSTANT,
    M_MODEL, M_RESET, M_GAMES, M_HELP, M_QUIT, M_COUNT
};

static bool game_settings_changed, global_settings_changed;

static void menu_label(list_t *l, int i, char *text, char *tag, uint32_t *colour) {
    (void)l;
    *colour = UI_FG;
    switch (i) {
    case M_RESUME: strcpy(text, "Pokracovat ve hre"); break;
    case M_SAVE: strcpy(text, "Ulozit pozici"); strcpy(tag, "F2"); break;
    case M_LOAD:
        strcpy(text, "Nahrat ulozenou pozici");
        strcpy(tag, "F3");
        if (!emu_quick_exists()) *colour = UI_DIM;
        break;
    case M_JOY: strcpy(text, "Joystick"); snprintf(tag, 24, "%s", input_joy_name(input_joy_mode())); break;
    case M_KNOB: strcpy(text, "Knoflik"); snprintf(tag, 24, "%s", input_knob_name(input_knob_mode())); break;
    case M_MOUSE: strcpy(text, "Mys"); snprintf(tag, 24, "%s", input_mouse_name(input_mouse_mode())); break;
    case M_OSK: strcpy(text, "Klavesnice na displeji"); strcpy(tag, input_osk_visible() ? "zap" : "vyp"); break;
    case M_LAYOUT: strcpy(text, "USB klavesnice"); strcpy(tag, input_qwertz() ? "QWERTZ (CZ)" : "QWERTY"); break;
    case M_VOLUME: strcpy(text, "Hlasitost"); snprintf(tag, 24, "%d/10", sound_get_volume()); break;
    case M_SMOOTH: strcpy(text, "Obraz"); strcpy(tag, video_smooth() ? "vyhlazeny" : "ostry"); break;
    case M_INSTANT: strcpy(text, "Nahravani z pasky"); strcpy(tag, tape_instant() ? "rychle" : "realne"); break;
    case M_MODEL:
        strcpy(text, "Model pro pasky");
        strcpy(tag, settings.model == MODEL_48 ? "48K" : settings.model == MODEL_128 ? "128K" : "auto");
        break;
    case M_RESET: strcpy(text, "Restart hry"); break;
    case M_GAMES: strcpy(text, "Vybrat jinou hru"); break;
    case M_HELP: strcpy(text, "Ovladani (napoveda)"); break;
    case M_QUIT: strcpy(text, "Konec - zpet do bootloaderu"); *colour = UI_WARN; break;
    }
}

static bool menu_adjust(list_t *l, int i, int dir) {
    (void)l;
    switch (i) {
    case M_JOY: settings.joy = (unsigned char)((settings.joy + JM_COUNT + dir) % JM_COUNT); game_settings_changed = true; break;
    case M_KNOB: settings.knob = (unsigned char)((settings.knob + KNOB_COUNT + dir) % KNOB_COUNT); game_settings_changed = true; break;
    case M_MOUSE: settings.mouse = (unsigned char)((settings.mouse + MOUSE_COUNT + dir) % MOUSE_COUNT); game_settings_changed = true; break;
    case M_OSK: input_osk_show(!input_osk_visible()); return true;
    case M_VOLUME: {
        int v = settings.volume + dir;
        settings.volume = (unsigned char)(v < 0 ? 0 : v > 10 ? 10 : v);
        global_settings_changed = true;
        break;
    }
    case M_LAYOUT: settings.qwertz = !settings.qwertz; global_settings_changed = true; break;
    case M_SMOOTH: settings.smooth = !settings.smooth; global_settings_changed = true; break;
    case M_INSTANT: settings.instant = !settings.instant; global_settings_changed = true; break;
    case M_MODEL: settings.model = (model_pref_t)((settings.model + 3 + dir) % 3); global_settings_changed = true; break;
    default: return false;
    }
    settings_apply();
    return true;
}

bool ui_confirm(const char *title, const char *text) {
    ui_header(title);
    body_clear();
    body_text(text, UI_FG);
    ui_footer("Klik / Enter = ano, drzet / Esc = ne");
    input_set_ui_mode(true);
    for (;;) {
        plat_poll();
        ui_event_t e;
        while (input_event(&e)) {
            if (e.type == EV_OK || (e.type == EV_TAP && e.y < H - FOOT_H))
                return true;
            if (e.type == EV_BACK || e.type == EV_MENU || e.type == EV_TAP)
                return false;
        }
    }
}

ui_result_t ui_game_menu(void) {
    static int sel;
    game_settings_changed = global_settings_changed = false;
    char title[64];
    snprintf(title, sizeof title, "%s", emu_game_name()[0] ? emu_game_name() : "ZX Spectrum");
    for (;;) {
        ui_header(title);
        ui_footer("Otacet/sipky: vyber, klik/Enter: potvrdit, vlevo/vpravo: zmenit");
        list_t l = { .count = M_COUNT, .sel = sel, .label = menu_label, .adjust = menu_adjust };
        l.top = sel >= ROWS ? sel - ROWS + 1 : 0;
        const int r = list_run(&l);
        sel = l.sel;
        ui_result_t res = UI_RESUME;
        bool done = true;
        switch (r) {
        case -1: case M_RESUME: break;
        case M_SAVE:
            ui_message("Ukladam", "Ukladam pozici na USB disk...", UI_FG);
            if (!emu_quick_save()) ui_alert("Chyba", "Pozici se nepodarilo ulozit.");
            break;
        case M_LOAD:
            if (!emu_quick_exists()) { ui_alert("Nahrat pozici", "Pro tuto hru zatim neni ulozena pozice."); done = false; break; }
            if (!emu_quick_load()) ui_alert("Chyba", "Pozici se nepodarilo nahrat.");
            break;
        case M_RESET: {
            char path[160];
            snprintf(path, sizeof path, "%s", emu_game_path());
            if (path[0]) {
                if (!emu_launch(path, settings.model)) ui_alert("Chyba", emu_error());
            } else {
                emu_power_on(zx.model);
            }
            break;
        }
        case M_GAMES: res = UI_NEW_GAME; break;
        case M_HELP: ui_help(); done = false; break;
        case M_QUIT:
            if (ui_confirm("Konec", "Restartovat do bootloaderu?\n\nTam lze z USB nahrat oficialni\nfirmware tiskarny (.bbf).")) res = UI_QUIT;
            else done = false;
            break;
        default:
            // value items: OK also changes them
            if (menu_adjust(&l, r, 1)) {}
            done = r == M_OSK;
            break;
        }
        if (done) {
            if (game_settings_changed) settings_save_game();
            if (global_settings_changed) settings_save();
            return res;
        }
    }
}
