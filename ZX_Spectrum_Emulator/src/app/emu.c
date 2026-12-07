// Machine control. See emu.h.
#include "emu.h"

#include <stdio.h>
#include <string.h>

#include "snapshot.h"
#include "sound.h"
#include "tape.h"
#include "vfs.h"
#include "video.h"

static int rom_model = -1; // model whose ROM is in memory
static char error[64];
static char game_path[160];
static const char *game_name = "";

// ---------------------------------------------------------------------------
// Typed keys
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t k1, k2;
} chord_t;

static chord_t typed[8];
static uint8_t typed_n, typed_i;
static uint16_t typed_wait;  // frames before the first key
static uint8_t typed_phase;  // frames into the current chord (down 0..3, up 4..7)
static uint16_t boot_fast;   // frames to run without showing them

static void type_keys(const chord_t *seq, uint8_t n, uint16_t wait) {
    memcpy(typed, seq, n * sizeof *seq);
    typed_n = n;
    typed_i = 0;
    typed_wait = wait;
    typed_phase = 0;
}

bool emu_typing(void) { return typed_i < typed_n; }

void emu_apply_typed_keys(void) {
    if (typed_i >= typed_n || typed_wait)
        return;
    if (typed_phase < 4) {
        zx_key(typed[typed_i].k1, true);
        zx_key(typed[typed_i].k2, true);
    }
}

static void typed_step(void) {
    if (typed_i >= typed_n)
        return;
    if (typed_wait) {
        typed_wait--;
        return;
    }
    if (++typed_phase >= 8) {
        typed_phase = 0;
        typed_i++;
    }
}

// ---------------------------------------------------------------------------
// ROMs
// ---------------------------------------------------------------------------

static bool load_rom_file(const char *name, uint8_t *dst) {
    static const char *const dirs[] = { ZX_ROM_DIR, "/ROM", "" };
    char path[64];
    for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        snprintf(path, sizeof path, "%s/%s", dirs[i], name);
        if (vfs_load(path, dst, 0x4000) == 0x4000)
            return true;
    }
    return false;
}

bool emu_power_on(zx_model_t model) {
    error[0] = 0;
    if (rom_model != (int)model) {
        rom_model = -1;
        if (model == ZX_128K) {
            if (!load_rom_file("128-0.rom", zx.rom[0]) || !load_rom_file("128-1.rom", zx.rom[1])) {
                snprintf(error, sizeof error, "Chybi ZX/ROM/128-0.rom a 128-1.rom");
                return false;
            }
        } else {
            if (!load_rom_file("48.rom", zx.rom[0])) {
                snprintf(error, sizeof error, "Chybi ZX/ROM/48.rom");
                return false;
            }
        }
        rom_model = (int)model;
    }
    tape_eject();
    zx_reset(model);
    sound_flush();
    video_invalidate();
    typed_n = typed_i = 0;
    boot_fast = 0;
    game_path[0] = 0;
    game_name = "";
    return true;
}

void emu_init(uint8_t *rom_mem, uint8_t *const banks[8]) {
    zx_init(rom_mem, banks);
    video_init();
    sound_reset();
}

const char *emu_error(void) { return error; }
const char *emu_game_path(void) { return game_path; }
const char *emu_game_name(void) { return game_name; }

// ---------------------------------------------------------------------------
// Games
// ---------------------------------------------------------------------------

static const char *ext_of(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot ? dot + 1 : "";
}

static bool ext_is(const char *name, const char *ext) {
    const char *e = ext_of(name);
    size_t i = 0;
    for (; e[i] && ext[i]; i++) {
        char c = e[i];
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c != ext[i])
            return false;
    }
    return e[i] == 0 && ext[i] == 0;
}

bool emu_is_game_file(const char *name) {
    return ext_is(name, "tap") || ext_is(name, "tzx") || ext_is(name, "z80") || ext_is(name, "sna");
}

static bool name_says_128(const char *name) {
    for (const char *p = name; *p; p++)
        if (p[0] == '1' && p[1] == '2' && p[2] == '8')
            return true;
    return false;
}

static void remember_game(const char *path) {
    snprintf(game_path, sizeof game_path, "%s", path);
    const char *slash = strrchr(game_path, '/');
    game_name = slash ? slash + 1 : game_path;
}

bool emu_launch(const char *path, model_pref_t pref) {
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;

    if (ext_is(name, "z80") || ext_is(name, "sna")) {
        zx_model_t model;
        if (!snap_probe(path, &model)) {
            snprintf(error, sizeof error, "Neznamy format snapshotu");
            return false;
        }
        if (!emu_power_on(model))
            return false;
        if (!snap_load(path)) {
            snprintf(error, sizeof error, "Snapshot se nepodarilo nacist");
            return false;
        }
        remember_game(path);
        return true;
    }

    if (ext_is(name, "tap") || ext_is(name, "tzx")) {
        zx_model_t model = pref == MODEL_128 ? ZX_128K
                         : pref == MODEL_48  ? ZX_48K
                         : (name_says_128(name) ? ZX_128K : ZX_48K);
        if (!emu_power_on(model))
            return false;
        if (!tape_insert(path)) {
            snprintf(error, sizeof error, "Soubor nejde otevrit");
            return false;
        }
        if (model == ZX_48K) {
            // K mode: J = LOAD, Symbol+P = ", Enter
            static const chord_t seq[] = {
                { ZXK_J, ZXK_NONE }, { ZXK_SYM, ZXK_P }, { ZXK_SYM, ZXK_P }, { ZXK_ENTER, ZXK_NONE },
            };
            type_keys(seq, 4, 90);
            boot_fast = 90 + 4 * 8;
        } else {
            // 128K menu: "Tape Loader" is the first item
            static const chord_t seq[] = { { ZXK_ENTER, ZXK_NONE } };
            type_keys(seq, 1, 60);
            boot_fast = 60 + 8;
        }
        remember_game(path);
        return true;
    }

    snprintf(error, sizeof error, "Tenhle typ souboru neumim");
    return false;
}

bool emu_frame(void) {
    zx_run_frame();
    typed_step();
    bool fast = false;
    if (boot_fast) {
        boot_fast--;
        fast = true;
    }
    if (tape_loader_active())
        fast = true;
    return fast;
}

// ---------------------------------------------------------------------------
// Quick save
// ---------------------------------------------------------------------------

static bool save_path(char *out, size_t n) {
    if (!game_name[0])
        return false;
    char base[VFS_NAME_MAX];
    snprintf(base, sizeof base, "%s", game_name);
    char *dot = strrchr(base, '.');
    if (dot)
        *dot = 0;
    snprintf(out, n, "%s/%s.sna", ZX_SAVE_DIR, base);
    return true;
}

bool emu_quick_save(void) {
    char p[160];
    if (!save_path(p, sizeof p))
        return false;
    vfs_mkdir(ZX_DIR);
    vfs_mkdir(ZX_SAVE_DIR);
    return snap_save_sna(p);
}

bool emu_quick_exists(void) {
    char p[160];
    if (!save_path(p, sizeof p))
        return false;
    const vfs_file_t f = vfs_open(p, false);
    if (f < 0)
        return false;
    vfs_close(f);
    return true;
}

bool emu_quick_load(void) {
    char p[160];
    if (!save_path(p, sizeof p))
        return false;
    zx_model_t model;
    if (!snap_probe(p, &model))
        return false;
    // keep the game (and its tape, for multi-load games) while switching state
    char keep[sizeof game_path];
    snprintf(keep, sizeof keep, "%s", game_path);
    const bool had_tape = tape_inserted();
    if (model != zx.model || rom_model != (int)model) {
        if (!emu_power_on(model))
            return false;
    } else {
        zx_reset(model);
    }
    const bool ok = snap_load(p);
    remember_game(keep);
    if (had_tape && keep[0])
        tape_insert(keep);
    video_invalidate();
    sound_flush();
    return ok;
}
