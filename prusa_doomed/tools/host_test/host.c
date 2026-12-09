// PC smoke test of the xBuddy firmware's engine (make host-test).
//
// The engine sources are compiled with -DXBUDDY for 32-bit x86, exactly the code that
// runs on the printer, with the processed WAD linked in the way attach_wad.py puts it
// in flash (iwad.S) and the zone heap capped at what the board has left (XB_ZONE).
// Instead of the knob, touch and display, a script drives the game:
//   title (demos of missing maps skipped) -> menu (READ THIS!, back) -> New Game (no
//   episode menu with one episode) -> every map in the WAD, in the vanilla order with the
//   secret map after E1M3: walk, turn, 3 clicks = exactly 3 shots with sound, a click at
//   a door opens it without a shot -> exit -> intermission ("Entering" the next map in
//   the WAD) -> ... -> end of the episode (finale text) -> the easter egg: the first map
//   again with the Prusament spool ahead (never before the finale), walk into it = god mode,
//   every weapon the WAD has, full ammo, armour, keys -> QUIT GAME: "no", then "yes".
// The touch test cheat (input.c) toggles god mode in the first map, and does nothing in
// the first intermission.
// Screenshots (240x160, PPM) go to the output directory; I_Error or a hang fails the run.
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"

#include "doomdef.h"
#include "doomtype.h"
#include "doomstat.h"
#include "d_event.h"
#include "d_main.h"
#include "g_game.h"
#include "global_data.h"
#include "i_system_e32.h"
#include "i_xbuddy.h"
#include "info.h"
#include "p_inter.h"
#include "lprintf.h"
#include "p_map.h"
#include "r_defs.h"
#include "r_main.h"
#include "w_wad.h"

#include <math.h>

#define SRC_W 240
#define SRC_H 160
#define MAX_FRAMES 20000

static const char *out_dir = ".";
static unsigned short framebuffer[SCREENWIDTH * SCREENHEIGHT];
#ifdef XB_HIRES
// The display (palette indices), sent to like the firmware does: the 3D view in strips,
// then the status bar (or the whole frame buffer) 2x. The screenshots show it.
static uint8_t display[2 * SRC_H][2 * SRC_W];
static bool strips_sent;

void I_XBuddyPushStrip(int s) {
    const uint8_t *src = (const uint8_t *)framebuffer;
    for (int y = 0; y < XB_VIEW_H; y++)
        memcpy(&display[y][s * SCREENWIDTH], src + y * SCREENWIDTH, SCREENWIDTH);
    strips_sent = true;
}

static void push_rows(int y0) {
    const uint8_t *src = (const uint8_t *)framebuffer;
    for (int y = y0; y < SRC_H; y++)
        for (int x = 0; x < SRC_W; x++)
            display[2 * y][2 * x] = display[2 * y][2 * x + 1] = display[2 * y + 1][2 * x] =
                display[2 * y + 1][2 * x + 1] = src[y * SRC_W + x];
}
#endif
static uint8_t rgb[256][3];
static int frame;      // frames shown (one game tic each)
static int fake_time;  // I_GetTime: advances with the frames
static int music_starts, effects;
static int fanfares, fanfare_frame = -1, fanfare_volume = -1;
static bool quit_called;

// Main menu on the printer (m_menu.c with XBUDDY): New Game, Options, READ THIS!, QUIT GAME.
#define MENU_READTHIS 2
#define MENU_QUIT     3

// The maps the game must play, in this order: the episode's maps in the WAD, in the
// vanilla order with the secret map where its secret exit leads (written independently
// of g_game.c, as a check of it).
static int expected_maps[9], expected_count;

static void expect_maps(int episode) {
    static const int secret_exit_map[5] = {0, 3, 5, 6, 2};
    char name[9];
    expected_count = 0;
    for (int m = 1; m <= 8; m++) {
        snprintf(name, sizeof(name), "E%dM%d", episode, m);
        if (W_CheckNumForName(name) != -1) expected_maps[expected_count++] = m;
        snprintf(name, sizeof(name), "E%dM9", episode);
        if (m == secret_exit_map[episode] && W_CheckNumForName(name) != -1) expected_maps[expected_count++] = 9;
    }
    printf("maps in the WAD, in the order of play:");
    for (int i = 0; i < expected_count; i++) printf(" E%dM%d", episode, expected_maps[i]);
    printf("\n");
}

// ---------------------------------------------------------------------------
// Zone heap: the board's malloc arena (RAM after .data/.bss). z_zone.c is compiled
// with -Dmalloc=host_zone_malloc, so Z_Init gets no more than the printer would.
// ---------------------------------------------------------------------------

#ifdef XB_HIRES
static unsigned zone_limit = 160992 - 3872; // its bigger tables: _heap_start 3872 B later (doom-xbuddy.map)
#else
static unsigned zone_limit = 160992;
#endif

void *host_zone_malloc(size_t size) {
    return size > zone_limit ? NULL : malloc(size);
}

// z_zone.c's private structures, to measure how full the zone gets.
typedef struct memblock_s {
    unsigned int size : 24;
    unsigned int tag : 4;
    void **user;
    struct memblock_s *next;
    struct memblock_s *prev;
} memblock_t;
typedef struct {
    memblock_t blocklist;
    memblock_t *rover;
} memzone_t;
extern memzone_t *mainzone;
static unsigned zone_min_free = ~0u;

static unsigned zone_free(void) {
    unsigned f = 0;
    for (memblock_t *b = mainzone->blocklist.next; b != &mainzone->blocklist; b = b->next)
        if (!b->user || b->tag >= PU_PURGELEVEL)
            f += b->size;
    return f;
}

// ---------------------------------------------------------------------------
// Log and errors
// ---------------------------------------------------------------------------

void xb_log_write(const char *s, unsigned int len) {
    fwrite(s, 1, len, stdout);
}

void I_Error(const char *error, ...) {
    va_list v;
    va_start(v, error);
    printf("\n*** I_Error at frame %d: ", frame);
    lvprintf(error, v);
    va_end(v);
    printf("\n");
    fflush(stdout);
    exit(1);
}

void I_Quit_e32(void) {
    printf("I_Quit at frame %d\n", frame);
    exit(3);
}

// ---------------------------------------------------------------------------
// Music: the real sound_glue.c finds the lump, this checks it is MIDI.
// ---------------------------------------------------------------------------

void music_start(const uint8_t *midi, uint32_t len) {
    music_starts++;
    if (len < 14 || memcmp(midi, "MThd", 4) != 0) {
        printf("*** music lump is not MIDI (len %u)\n", (unsigned)len);
        exit(1);
    }
    printf("music: %u byte MIDI, format %d (frame %d)\n", (unsigned)len, midi[9], frame);
}
void music_stop(void) {}
void music_pause(bool paused) { (void)paused; }
void music_set_volume(int volume) { (void)volume; }

// The fanfare: the real sound_glue.c picks the volume.
void fanfare_play(int volume) {
    fanfares++;
    fanfare_frame = frame;
    fanfare_volume = volume;
}

// Weapon sounds: the real sound_glue.c makes them or finds the DP* lump, this checks the format.
void sfx_play(const uint8_t *dp, uint32_t len, int volume) {
    const unsigned n = len >= 4 ? dp[2] | dp[3] << 8 : 0;
    if (len < 5 || dp[0] || dp[1] || n + 4 > len) {
        printf("*** effect lump is not a PC speaker sound (len %u)\n", (unsigned)len);
        exit(1);
    }
    if (effects++ < 5)
        printf("effect: %u tones, volume %d (frame %d)\n", n, volume, frame);
}

bool I_XBuddyHasTouch(void) { return true; }
void I_XBuddyQuit(void) {
    quit_called = true;
    printf("quit to bootloader confirmed (frame %d)\n", frame);
}

// ---------------------------------------------------------------------------
// Video
// ---------------------------------------------------------------------------

void I_InitScreen_e32(void) {}
void I_CreateBackBuffer_e32(void) { memset(framebuffer, 0, sizeof(framebuffer)); }
unsigned short *I_GetBackBuffer(void) { return framebuffer; }
unsigned short *I_GetFrontBuffer(void) { return framebuffer; }
int I_GetVideoWidth_e32(void) { return 120; }
int I_GetVideoHeight_e32(void) { return 160; }

void I_SetPallete_e32(const unsigned short *pal) {
    if (!pal) return;
    for (int i = 0; i < 256; i++) {
        const unsigned c = pal[i];
        rgb[i][0] = (c & 0x1F) << 3;
        rgb[i][1] = ((c >> 5) & 0x1F) << 3;
        rgb[i][2] = ((c >> 10) & 0x1F) << 3;
    }
}

static void snap(const char *name) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%04d-%s.ppm", out_dir, frame, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
#ifdef XB_HIRES
    enum { SNAP_W = 2 * SRC_W, SNAP_H = 2 * SRC_H };
    const uint8_t *src = &display[0][0];
#else
    enum { SNAP_W = SRC_W, SNAP_H = SRC_H };
    const uint8_t *src = (const uint8_t *)framebuffer;
#endif
    fprintf(f, "P6\n%d %d\n255\n", SNAP_W, SNAP_H);
    for (int i = 0; i < SNAP_W * SNAP_H; i++)
        fwrite(rgb[src[i]], 1, 3, f);
    fclose(f);
    // a screen that is one flat colour means nothing was drawn
    int distinct = 0;
    static bool seen[256];
    memset(seen, 0, sizeof(seen));
    for (int i = 0; i < SNAP_W * SNAP_H; i++)
        if (!seen[src[i]]) { seen[src[i]] = true; distinct++; }
    printf("snap %s (%d colours)\n", path, distinct);
}

// ---------------------------------------------------------------------------
// The script
// ---------------------------------------------------------------------------

enum { ST_TITLE, ST_MENU, ST_LEVEL, ST_INTER, ST_FINALE, ST_BONUS };
static int state = ST_TITLE, state_frame, last_map = -1, maps_played, inter_count, finale_frame;
static bool hold_up;
static int clicks; // knob clicks for the next ticcmd
static bool god_request; // the touch test cheat for the next ticcmd
static short turn;
static const char *pending_snap;  // taken in I_FinishUpdate, after the frame is drawn
static int menu_step;

// Smart click test: stand in front of a normal door (special 1), click, and check
// the door opens (use) without a shot being fired.
static const line_t *door_line;
static int door_ammo, door_ceiling, doors_tested;

static bool door_setup(void) {
    for (int i = 0; i < _g->numlines; i++) {
        const line_t *l = &_g->lines[i];
        if (LN_SPECIAL(l) != 1 || l->sidenum[1] == NO_INDEX)
            continue;
        const double len = sqrt((double)l->dx * l->dx + (double)l->dy * l->dy);
        if (len < 32)
            continue;
        const double mx = (l->v1.x + l->v2.x) / 2.0, my = (l->v1.y + l->v2.y) / 2.0;
        const double nx = l->dy / len, ny = -l->dx / len;  // front = right side of v1->v2
        const fixed_t px = (fixed_t)((mx + nx * 40) * FRACUNIT), py = (fixed_t)((my + ny * 40) * FRACUNIT);
        if (R_PointInSector(px, py) != LN_FRONTSECTOR(l))
            continue;
        mobj_t *mo = _g->player.mo;
        if (!P_TeleportMove(mo, px, py, false))
            continue;
        mo->z = mo->floorz;
        mo->momx = mo->momy = 0;
        mo->angle = R_PointToAngle2(px, py, (fixed_t)(mx * FRACUNIT), (fixed_t)(my * FRACUNIT));
        door_line = l;
        door_ammo = _g->player.ammo[am_clip];
        door_ceiling = LN_BACKSECTOR(l)->ceilingheight;
        printf("door test: line %d, player at (%d,%d)\n", i, px >> FRACBITS, py >> FRACBITS);
        return true;
    }
    return false;
}

static void key(int k, bool down) {
    event_t ev;
    ev.type = down ? ev_keydown : ev_keyup;
    ev.data1 = k;
    D_PostEvent(&ev);
}

static void tap(int k) {  // press now, release on the next tic
    static int release_key = -1;
    if (release_key >= 0) key(release_key, false);
    release_key = k;
    if (k >= 0) key(k, true);
}

static void enter(int s) {
    state = s;
    state_frame = frame;
}

static void click(void) { clicks++; }

// The easter egg's spools in the level (through the sectors' thing lists: every thing is
// there, thinking or not).
static int spools(mobj_t **found) {
    int n = 0;
    for (int i = 0; i < _g->numsectors; i++)
        for (mobj_t *mo = _g->sectors[i].thinglist; mo; mo = mo->snext)
            if (mo->type == MT_PRUSAMENT) {
                if (found) *found = mo;
                n++;
            }
    return n;
}

// QUIT GAME (last item, one up from New Game): first "no" (B), then "yes" (A).
// q counts frames from the start; true once the quit was confirmed.
static bool quit_sequence(int q) {
    static bool said_no;
    static int asked_at = -1;
    if (q == 0 || q == 40) tap(KEYD_START);
    if (q > 0 && q < 80 && q % 6 == 3 && _g->menuactive && !_g->messageToPrint) {
        if (_g->itemOn != MENU_QUIT) tap(KEYD_UP);
        else tap(KEYD_A);
    }
    if (_g->messageToPrint && !said_no && asked_at < 0) {
        asked_at = q;
        pending_snap = "quit-prompt"; // drawn this frame, answered later
    }
    if (asked_at >= 0 && q == asked_at + 6 && !said_no) {
        tap(KEYD_B);
        said_no = true;
    } else if (q > 40 && q % 6 == 0 && _g->messageToPrint && said_no) {
        tap(KEYD_A);
    }
    if (q == 36 && (quit_called || !said_no)) { printf("*** quit prompt: B did not cancel\n"); exit(1); }
    if (q > 120 && !quit_called) { printf("*** QUIT GAME never asked / confirmed\n"); exit(1); }
    return quit_called;
}

static void script(void) {
    const int t = frame - state_frame;
    static unsigned shots0;
    tap(-1);
    turn = 0;
    hold_up = false;

    switch (state) {
    case ST_TITLE:
        if (t > 5 && _g->gamestate != GS_DEMOSCREEN && !_g->demoplayback) {
            printf("*** not in the title loop at frame %d\n", frame);
            exit(1);
        }
        if (t == 3) pending_snap = "title";
        // the title stays 30 s, then the demo loop advances (demos of missing maps skipped)
        if (t == 35 * 32) pending_snap = "title-after-30s";
        if (t == 35 * 45) pending_snap = "title-after-45s";
        if (t == 35 * 46) { tap(KEYD_START); enter(ST_MENU); menu_step = 0; }
        break;
    case ST_MENU:
        // START opened the main menu (no logo, no Load/Save Game): READ THIS! (2 down),
        // back with B (what holding the knob sends), up to New Game; one episode =
        // straight to the skill.
        if (t == 10) pending_snap = "menu";
        if (t == 20 || t == 24) tap(KEYD_DOWN);
        if (t == 40) tap(KEYD_A);
        if (t == 50) pending_snap = "readthis";
        if (t == 60) tap(KEYD_B);
        if (t == 70) {
            pending_snap = "menu-back";
            if (!_g->menuactive || _g->itemOn != MENU_READTHIS) { printf("*** B did not go back to the main menu\n"); exit(1); }
        }
        if (t == 80 || t == 84) tap(KEYD_UP);
        if (t == 100) tap(KEYD_A);
        if (t == 110) pending_snap = "menu-skill";
        if (t == 120) tap(KEYD_A);
        if (_g->gamestate == GS_LEVEL && t > 120) enter(ST_LEVEL);
        if (t > 400) { printf("*** New Game did not start a level\n"); exit(1); }
        break;
    case ST_LEVEL: {
        if (_g->gamestate != GS_LEVEL) {
            if (_g->gamestate == GS_INTERMISSION) { enter(ST_INTER); break; }
            if (_g->gamestate == GS_FINALE) { enter(ST_FINALE); break; }
        }
        if (_g->gamemap != last_map) {
            last_map = _g->gamemap;
            if (!maps_played) expect_maps(_g->gameepisode);
            if (maps_played >= expected_count || _g->gamemap != expected_maps[maps_played]) {
                printf("*** E%dM%d started, expected %s\n", _g->gameepisode, _g->gamemap,
                       maps_played >= expected_count ? "the end of the episode" : "another map");
                exit(1);
            }
            maps_played++;
            state_frame = frame;
            if (spools(NULL) || _g->prusament || fanfares) {
                printf("*** a Prusament spool or its fanfare before the game was finished\n");
                exit(1);
            }
            _g->player.cheats |= CF_GODMODE;  // the script walks blind
            printf("level E%dM%d started, zone free %u of %u B\n", _g->gameepisode, _g->gamemap,
                   zone_free(), zone_limit);
            break;
        }
        static char name[32];
        if (t == 5) { snprintf(name, sizeof(name), "E%dM%d-start", _g->gameepisode, _g->gamemap); pending_snap = name; }
        // the touch test cheat: god mode off, then on again (the script's own)
        if (maps_played == 1 && (t == 6 || t == 8)) god_request = true;
        if (maps_played == 1 && (t == 7 || t == 9)) {
            const bool god = _g->player.cheats & CF_GODMODE;
            if (t == 9) printf("cheat test: god mode off, then on again\n");
            if (god != (t == 9)) { printf("*** the touch cheat did not toggle god mode\n"); exit(1); }
        }
        if (t > 10 && t < 150) { hold_up = true; turn = (t / 40) & 1 ? 300 : -300; }
        if (t == 150) { snprintf(name, sizeof(name), "E%dM%d-walked", _g->gameepisode, _g->gamemap); pending_snap = name; }
        // three clicks = exactly three shots, nothing more afterwards (no autofire)
        if (t == 160) shots0 = xb_shots_fired;
        if (t == 165 || t == 175 || t == 185) click();
        if (t == 168) { snprintf(name, sizeof(name), "E%dM%d-fire", _g->gameepisode, _g->gamemap); pending_snap = name; }
        if (t == 260) {
            const unsigned shots = xb_shots_fired - shots0;
            printf("click test: 3 clicks, %u shot(s)\n", shots);
            if (shots != 3) { printf("*** clicks and shots don't match\n"); exit(1); }
        }
        if (t > 200 && t < 330) { turn = 1200; hold_up = (t / 20) & 1; }
        if (t == 330) { snprintf(name, sizeof(name), "E%dM%d-turned", _g->gameepisode, _g->gamemap); pending_snap = name; }
        if (t == 340) { tap(KEYD_SELECT); }  // automap on
        if (t == 350) { snprintf(name, sizeof(name), "E%dM%d-automap", _g->gameepisode, _g->gamemap); pending_snap = name; }
        if (t == 360 || t == 365) { tap(KEYD_SELECT); }  // overlay, then off
        if (t == 380 && !door_setup()) state_frame -= 60;  // no door: straight to the exit
        if (t == 382) { pending_snap = "door-before"; shots0 = xb_shots_fired; }
        if (t == 385) click();
        if (t == 430) {
            const int rose = LN_BACKSECTOR(door_line)->ceilingheight - door_ceiling;
            const int shots = door_ammo - _g->player.ammo[am_clip] + (int)(xb_shots_fired - shots0);
            printf("door test: ceiling rose %d units, %d shot(s) fired\n", rose >> FRACBITS, shots);
            if (rose <= 0 || shots) { printf("*** smart click did not open the door\n"); exit(1); }
            doors_tested++;
            pending_snap = "door-open";
        }
        if (t == 440) {
            printf("exit E%dM%d, zone free %u B\n", _g->gameepisode, _g->gamemap, zone_free());
            G_ExitLevel();
        }
        if (t > 560) { printf("*** G_ExitLevel did not leave the level\n"); exit(1); }
        break;
    }
    case ST_INTER: {
        static char name[32];
        if (t == 1) inter_count++;
        static int god_before;
        if (t == 2) { god_before = _g->player.cheats & CF_GODMODE; god_request = inter_count == 1; }
        if (t == 3 && (_g->player.cheats & CF_GODMODE) != god_before) {
            printf("*** the touch cheat acted outside a level\n");
            exit(1);
        }
        if (t == 20) { snprintf(name, sizeof(name), "intermission%d", inter_count); pending_snap = name; }
        if (t >= 60 && t % 30 == 0) click();  // a click speeds the counters up, then goes on
        if (t == 105) { snprintf(name, sizeof(name), "intermission%d-next", inter_count); pending_snap = name; }
        if (_g->gamestate == GS_LEVEL) enter(ST_LEVEL);
        else if (_g->gamestate == GS_FINALE) enter(ST_FINALE);
        if (t > 1500) { printf("*** stuck in the intermission\n"); exit(1); }
        break;
    }
    case ST_FINALE:
        // the whole ending text typed out (a character every 3 ticks, TEXTSPEED in f_finale.c)
        if (t == 30 + 3 * (int)strlen(_g->finaletext)) pending_snap = "finale-text";
        if (_g->finalestage) { printf("*** the end picture instead of the easter egg\n"); exit(1); }
        if (fanfares) { printf("*** a fanfare before the spool was picked up\n"); exit(1); }
        if (_g->gamestate == GS_LEVEL) { finale_frame = frame; enter(ST_BONUS); }
        if (t > 3000) { printf("*** the finale never started the easter egg\n"); exit(1); }
        break;
    case ST_BONUS: {
        // The first map again, the spool ahead: walk into it, check what it gave, quit.
        static mobj_t *spool;
        static int picked_at = -1;
        mobj_t *mo = _g->player.mo;
        if (t == 1) {
            const int n = spools(&spool);
            if (_g->gamemap != expected_maps[0] || n != 1 || !_g->prusament) {
                printf("*** easter egg: E%dM%d with %d spool(s), unlocked %d\n", _g->gameepisode,
                       _g->gamemap, n, _g->prusament);
                exit(1);
            }
            const double dx = (spool->x - mo->x) / 65536.0, dy = (spool->y - mo->y) / 65536.0;
            const angle_t to = R_PointToAngle2(mo->x, mo->y, spool->x, spool->y);
            const double off = (int)(to - mo->angle) / 4294967296.0 * 360;
            printf("easter egg: E%dM%d again, the spool %.0f units away, %.0f degrees off ahead\n",
                   _g->gameepisode, _g->gamemap, sqrt(dx * dx + dy * dy), off);
            if (sqrt(dx * dx + dy * dy) < 32 || off < -50 || off > 50) {
                printf("*** the spool is not in front of the player\n");
                exit(1);
            }
            // the script's own god mode (cheats survive a new game, like PrBoom's): off, so
            // that the spool has to give it
            _g->player.cheats &= ~CF_GODMODE;
        }
        if (t == 3) pending_snap = "egg-spool";
        if (t == 9) mo->angle = R_PointToAngle2(mo->x, mo->y, spool->x, spool->y);
        if (picked_at < 0 && t > 10) {
            hold_up = true;
            if (_g->player.cheats & CF_GODMODE) {
                const player_t *pl = &_g->player;
                picked_at = t;
                printf("easter egg: spool picked up after %d tics: god mode, health %d, armour %d, "
                       "weapons", t - 10, pl->health, pl->armorpoints);
                static const char *const names[NUMWEAPONS] = {
                    "fist", "pistol", "shotgun", "chaingun", "rockets", "plasma", "bfg", "chainsaw", "ssg"};
                for (int w = 0; w < NUMWEAPONS; w++)
                    if (pl->weaponowned[w]) printf(" %s", names[w]);
                int keys = 0;
                for (int k = 0; k < NUMCARDS; k++) keys += pl->cards[k];
                printf(", ammo %d/%d/%d/%d, %d keys\n", pl->ammo[am_clip], pl->ammo[am_shell],
                       pl->ammo[am_misl], pl->ammo[am_cell], keys);
                const bool ok = pl->health == 100 && pl->armorpoints == 200 && keys == NUMCARDS &&
                    pl->weaponowned[wp_shotgun] && pl->weaponowned[wp_chaingun] &&
                    pl->weaponowned[wp_missile] && pl->weaponowned[wp_chainsaw] &&
                    !pl->weaponowned[wp_plasma] && !pl->weaponowned[wp_bfg] &&
                    pl->ammo[am_misl] == pl->maxammo[am_misl] && pl->maxammo[am_misl] == 100 &&
                    pl->ammo[am_cell] == 0 && pl->pendingweapon == wp_missile && spools(NULL) == 0;
                if (!ok) { printf("*** the spool did not give IDDQD + IDKFA\n"); exit(1); }
                // The fanfare: once, in the tic of the pickup, at the full default volume.
                printf("easter egg: fanfare %d time(s), %d tic(s) before the check, volume %d\n",
                       fanfares, frame - fanfare_frame, fanfare_volume);
                if (fanfares != 1 || frame - fanfare_frame > 1 || fanfare_volume != 15) {
                    printf("*** no fanfare at the pickup\n");
                    exit(1);
                }
            }
            if (t > 300) { printf("*** the spool was never picked up\n"); exit(1); }
        }
        if (picked_at >= 0) {
            const int a = t - picked_at;
            if (a == 2) pending_snap = "egg-picked";
            if (a == 40) {
                pending_snap = "egg-rockets";
                if (_g->player.readyweapon != wp_missile) { printf("*** no rocket launcher in the hands\n"); exit(1); }
            }
            if (a >= 60 && quit_sequence(a - 60)) {
                if (maps_played != expected_count) {
                    printf("*** %d of the %d maps played\n", maps_played, expected_count);
                    exit(1);
                }
                if (fanfares != 1) { printf("*** %d fanfares\n", fanfares); exit(1); }
                printf("OK: %d map(s) played, %d door(s) opened by a click, %d intermission(s), "
                       "finale at frame %d, easter egg spool picked up with its fanfare, "
                       "%d music start(s), %d weapon sound(s), quit confirmed, "
                       "zone min free %u of %u B\n",
                       maps_played, doors_tested, inter_count, finale_frame, music_starts, effects,
                       zone_min_free, zone_limit);
                if (!effects) { printf("*** no weapon sounds\n"); exit(1); }
                exit(0);
            }
        }
        break;
    }
    }
}

void I_XBuddyTiccmd(xb_ticcmd_extra_t *extra) {
    extra->angleturn = turn;
    extra->clicks = (unsigned char)clicks;
    clicks = 0;
    extra->weapon_next = false;
    extra->god_mode = god_request;
    god_request = false;
}

void I_ProcessKeyEvents(void) {
    static bool up_down;
    script();
    if (hold_up != up_down) {
        key(KEYD_UP, hold_up);
        up_down = hold_up;
    }
}

void I_FinishUpdate_e32(const byte *srcBuffer, const unsigned short *pallete, const unsigned int width,
                        const unsigned int height) {
    (void)srcBuffer; (void)pallete; (void)width; (void)height;
#ifdef XB_HIRES
    push_rows(strips_sent ? XB_VIEW_H / 2 : 0); // after the strips only the status bar
    strips_sent = false;
#endif
    if (pending_snap) {
        snap(pending_snap);
        pending_snap = NULL;
    }
    if (mainzone) {
        const unsigned f = zone_free();
        if (f < zone_min_free) zone_min_free = f;
    }
    frame++;
    fake_time++;
    if (frame > MAX_FRAMES) {
        printf("*** timeout: state %d at frame %d\n", state, frame);
        exit(2);
    }
}

int I_GetTime_e32(void) {
    // One tic per frame. If the loop spins without drawing, let time move on anyway.
    static int calls, last;
    if (fake_time == last && ++calls > 100) { fake_time++; calls = 0; }
    if (fake_time != last) { last = fake_time; calls = 0; }
    return fake_time;
}

extern int doom_main(int argc, const char *const *argv);

int main(int argc, char **argv) {
    if (argc > 1) out_dir = argv[1];
    const char *z = getenv("XB_ZONE");
    if (z) zone_limit = (unsigned)strtoul(z, NULL, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("host test: zone heap limit %u B, screenshots in %s\n", zone_limit, out_dir);
    static const char *const args[] = { "doom", 0 };
    doom_main(1, args);
    return 0;
}

// newlib has itoa (g_game.c uses it for the save slot names), glibc doesn't.
char *itoa(int value, char *str, int base) {
    char tmp[34];
    int i = 0, neg = value < 0 && base == 10;
    unsigned v = neg ? -(unsigned)value : (unsigned)value;
    do { tmp[i++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % base]; v /= base; } while (v);
    char *s = str;
    if (neg) *s++ = '-';
    while (i) *s++ = tmp[--i];
    *s = 0;
    return str;
}

// newlib's strupr (r_data.c), missing in glibc.
char *strupr(char *s) {
    for (char *p = s; *p; p++)
        if (*p >= 'a' && *p <= 'z') *p -= 'a' - 'A';
    return s;
}
