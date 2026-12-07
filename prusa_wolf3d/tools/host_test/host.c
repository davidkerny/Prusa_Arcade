// PC test of prusa_wolf3d: the engine, the port and the board's knob/touch logic
// (platform/xbuddy/input.c, against fake pins) on a PC, with the real game data.
//
// The clock is simulated: it moves only while the game waits (SDL_Delay, CalcTics), one
// millisecond at a time, and every millisecond the knob and touch pins are set by the
// script below and sampled by input.c, as SysTick does on the printer. The script goes
// through the title, the menus with the knob, every map in the data (walking with touch,
// turning with the knob, shooting and opening a door with clicks, a secret wall, the touch
// test cheat, a death), the intermissions, the end of the episode and QUIT GAME; it saves
// screenshots of what the display shows. RAM is not capped here (a 64-bit PC needs more
// for the same structures): the board's RAM is checked on the ARM build (the linker map).
//
//   wolf-host <data.pack> <shot dir>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

// the board's headers first: wl_def.h packs every struct after it (#pragma pack(1))
#include "board.h"   // tools/unit_test/fake: GPIO ports as plain structs
#include "touch.h"
#include "input.h"
#include "wl_def.h"
#include "xb_port.h"

GPIO_TypeDef fake_gpioa, fake_gpiob, fake_gpioc, fake_gpiod, fake_gpioe, fake_gpiof, fake_gpiog;
volatile uint32_t g_ms;
uint8_t fake_otp[64];
touch_point_t fake_touch;
bool fake_touching;

extern boolean xb_playing;
extern int xb_menu_depth;
extern unsigned xb_attacks;      // wl_agent.c: Cmd_Fire calls
extern CP_iteminfo MainItems, NewEitems, NewItems;
extern int xb_frames;

static const char *shot_dir;
static uint8_t *pack;
static long pack_len;
static uint8_t display[XB_SCREENH][XB_SCREENW][3]; // what the display shows
static int shots, presents;
static long sfx_count, music_count;
static int failures;

#define LOG(...) do { printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
#define FAIL(...) do { printf("*** "); printf(__VA_ARGS__); printf("\n"); failures++; } while (0)

// ---------------------------------------------------------------------------
// The port
// ---------------------------------------------------------------------------

const uint8_t *xb_pack(uint32_t *length) { *length = (uint32_t)pack_len; return pack; }

void xb_present(const uint8_t *fb, const uint32_t *pal, int x, int y, int w, int h) {
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > XB_SCREENW || y + h > XB_SCREENH)
        FAIL("present out of the screen: %d,%d %dx%d", x, y, w, h);
    for (int r = y; r < y + h; r++)
        for (int c = x; c < x + w; c++) {
            const uint32_t v = pal[fb[r * XB_SCREENW + c]];
            display[r][c][0] = (uint8_t)(v >> 16); // sent as B, G, R (lcd.c)
            display[r][c][1] = (uint8_t)(v >> 8);
            display[r][c][2] = (uint8_t)v;
        }
    presents++;
    // The display's SPI (42 MHz, 3 bytes a pixel) sets the board's frame rate: let that much
    // simulated time pass. shortcut: the CPU's drawing time is not counted (it overlaps the
    // DMA on the board), measure it in MINI404 or on a printer to be exact.
    static uint32_t bits;
    bits += (uint32_t)(w * h * 24);
    xb_delay_ms(bits / 42000);
    bits %= 42000;
}

void xb_delay_ms(uint32_t ms);

static void snap(const char *name) {
    char path[256];
    snprintf(path, sizeof(path), "%s/%02d-%s.ppm", shot_dir, ++shots, name);
    FILE *f = fopen(path, "wb");
    if (!f) { FAIL("can't write %s", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", XB_SCREENW, XB_SCREENH);
    for (int r = 0; r < XB_SCREENH; r++)
        for (int c = 0; c < XB_SCREENW; c++) {
            uint8_t px[3];
            for (int k = 0; k < 3; k++) px[k] = (display[r][c][k] & 0xFC) | (display[r][c][k] >> 6);
            fwrite(px, 1, 3, f);
        }
    fclose(f);
    LOG("snap %02d-%s", shots, name);
}

void xb_sfx(const uint8_t *dp, uint32_t len, int volume) { if (dp && len) sfx_count++; (void)volume; }
void xb_music_start(const uint8_t *midi, uint32_t len) {
    if (len < 22 || memcmp(midi, "MThd", 4)) FAIL("music: not MIDI");
    music_count++;
}
void xb_music_stop(void) {}
void xb_music_pause(bool paused) { (void)paused; }
bool xb_has_touch(void) { return true; }

static int last_damage;
static bool last_flash;
void xb_frame_done(bool in_level, int damagecount, bool muzzle_flash) {
    (void)in_level;
    last_damage = damagecount;
    last_flash = muzzle_flash;
}

void xb_log(const char *fmt, ...) {
    va_list v;
    va_start(v, fmt);
    printf("log: ");
    vprintf(fmt, v);
    printf("\n");
    va_end(v);
}

static void finish(void);

void xb_quit(void) {
    LOG("quit: to the bootloader, after %u ms of simulated time", (unsigned)g_ms);
    finish();
}

void xb_fatal(const char *msg) {
    FAIL("error: %s", msg);
    snap("error");
    finish();
}

uint32_t xb_ticks_ms(void) { return g_ms; }

// ---------------------------------------------------------------------------
// Fake knob and touch: pins as the printer's (PG3 button, PD13/PD12 encoder, idle high)
// ---------------------------------------------------------------------------

static bool knob_down;
static int enc_state;           // index into the Gray sequence
static const uint8_t gray[4] = { 3, 1, 0, 2 }; // +1 quarter step each (clockwise)

static void set_pins(void) {
    fake_gpiog.IDR = knob_down ? 0 : (1u << 3);
    const uint8_t s = gray[enc_state & 3];
    fake_gpiod.IDR = ((s & 1) ? (1u << 13) : 0) | ((s & 2) ? (1u << 12) : 0);
}

// ---------------------------------------------------------------------------
// The script: a list of steps, each run every simulated millisecond until it says done.
// ---------------------------------------------------------------------------

typedef bool (*step_fn)(uint32_t t, int arg); // t = ms since the step began
typedef struct { step_fn fn; int arg; const char *note; } step_t;

static uint32_t step_t0;
static int step_i;
static int turn_left_steps;   // knob: quarter steps still to do (sign = direction)
static uint32_t turn_next;

static void tick_knob(void) {
    if (turn_left_steps && g_ms >= turn_next) {
        if (turn_left_steps > 0) { enc_state++; turn_left_steps--; }
        else { enc_state--; turn_left_steps++; }
        turn_next = g_ms + 4;
    }
}

static void turn(int detents) { turn_left_steps += detents * 2; turn_next = g_ms; }

static bool s_wait(uint32_t t, int ms) { return t >= (uint32_t)ms; }
static bool s_click(uint32_t t, int unused) {
    (void)unused;
    knob_down = t < 120;
    return t >= 400;
}
static bool s_hold(uint32_t t, int ms) {
    knob_down = t < (uint32_t)ms;
    return t >= (uint32_t)ms + 300;
}
static bool s_snap(uint32_t t, int unused) { (void)t; (void)unused; return true; }

// in a level, playing (not a demo, no menu)
static bool playing(void) { return xb_playing && !demoplayback && !xb_menu_depth && ingame; }

static bool s_until_playing(uint32_t t, int timeout) {
    if (playing()) return true;
    if (t > (uint32_t)timeout) { FAIL("not in a level after %d ms", timeout); return true; }
    return false;
}

// Click whenever nothing happens on screen any more, until a level is being played.
static bool s_click_until_playing(uint32_t t, int timeout) {
    static int last_presents;
    static uint32_t quiet_since;
    if (playing()) { knob_down = false; return true; }
    if (t == 0) { last_presents = presents; quiet_since = 0; }
    if (presents != last_presents) { last_presents = presents; quiet_since = t; }
    (void)quiet_since;
    knob_down = t % 1500 >= 600 && t % 1500 < 720;  // BJ breathes on the intermission: no quiet screen
    if (t > (uint32_t)timeout) { FAIL("not in a level after clicking for %d ms", timeout); return true; }
    return false;
}

static bool menu_to(CP_iteminfo *items, int pos, uint32_t t) {
    static uint32_t next;
    if (t == 0) next = 0;
    if (items->curpos == pos && !turn_left_steps) return true;
    if (getenv("TRACE") && t % 500 == 0) LOG("menu_to t=%u cur=%d up=%d dn=%d enc=%d", t, items->curpos, Keyboard[sc_UpArrow], Keyboard[sc_DownArrow], enc_state);
    if (t >= next && !turn_left_steps) {
        turn(items->curpos > pos ? -1 : 1);
        next = t + 300;
    }
    if (t > 20000) { FAIL("menu: can't reach item %d (at %d)", pos, items->curpos); return true; }
    return false;
}
static bool s_main_menu_to(uint32_t t, int pos) { return menu_to(&MainItems, pos < 0 ? MainItems.amount + pos : pos, t); }
static bool s_episode_menu_to(uint32_t t, int pos) { return menu_to(&NewEitems, pos, t); }

static bool s_walk(uint32_t t, int ms) {
    fake_touching = t < (uint32_t)ms;
    fake_touch.x = 100;
    fake_touch.y = ms > 0 ? 60 : 260;
    return t >= (uint32_t)ms;
}

static bool s_turn(uint32_t t, int detents) {
    if (t == 0) turn(detents);
    return t > 50 && !turn_left_steps;
}

// Clicks into open space must fire, one shot per click.
static bool s_fire(uint32_t t, int clicks) {
    static unsigned a0;
    if (t == 0) {
        a0 = xb_attacks;
        for (int k = 0; k < 8 && XB_ClickUses(); k++) // a wall ahead: the click would use
            player->angle = (player->angle + ANGLES / 4) % ANGLES;
    }
    const uint32_t k = t % 700;
    knob_down = (int)(t / 700) < clicks && k < 100;
    if (t >= (uint32_t)clicks * 700 + 600) {
        const unsigned n = xb_attacks - a0;
        if (n != (unsigned)clicks) FAIL("%d clicks fired %u shots", clicks, n);
        else LOG("shot: %d clicks = %u shots", clicks, n);
        return true;
    }
    return false;
}

// Put the player next to a door (or a secret wall) facing it, click once: it must open.
static int door_x, door_y;
static bool find_door(void) {
    for (int i = 0; i < doornum; i++) {
        const doorobj_t *d = &doorobjlist[i];
        if (d->lock != dr_normal || d->action != dr_closed) continue;
        const int dx = d->vertical ? 1 : 0, dy = d->vertical ? 0 : 1;
        for (int s = -1; s <= 1; s += 2) {
            const int px = d->tilex + s * dx, py = d->tiley + s * dy;
            if (tilemap[px][py] || actorat[px][py]) continue;
            door_x = d->tilex; door_y = d->tiley;
            player->tilex = px; player->tiley = py;
            player->x = ((int32_t)px << TILESHIFT) + TILEGLOBAL / 2;
            player->y = ((int32_t)py << TILESHIFT) + TILEGLOBAL / 2;
            // angle towards the door: east 0, north 90, west 180, south 270
            player->angle = dx ? (s < 0 ? 0 : 180) : (s < 0 ? 270 : 90);
            return true;
        }
    }
    return false;
}

static bool s_door(uint32_t t, int unused) {
    (void)unused;
    static unsigned a0;
    static bool ok;
    if (t == 0) {
        ok = find_door();
        if (!ok) { LOG("door: no free closed door in this map"); return true; }
        a0 = xb_attacks;
    }
    if (t == 250 && !XB_ClickUses()) { // e.g. the boss in sight: the click fires, as designed
        LOG("door: an enemy is in the line of fire here, door click not tested");
        return true;
    }
    knob_down = t >= 300 && t < 400;
    if (t >= 1500) {
        const int d = tilemap[door_x][door_y] & ~BIT_DOOR;
        const int action = doorobjlist[d].action;
        if (action == dr_closed) FAIL("door at %d,%d: a click didn't open it", door_x, door_y);
        else LOG("door: a click opened the door at %d,%d (%u shots)", door_x, door_y, xb_attacks - a0);
        if (xb_attacks != a0) FAIL("door: the click fired as well");
        return true;
    }
    return false;
}

static bool s_secret(uint32_t t, int unused) {
    (void)unused;
    static bool found;
    if (t == 0) {
        found = false;
        for (int y = 1; y < MAPSIZE - 1 && !found; y++)
            for (int x = 1; x < MAPSIZE - 1 && !found; x++) {
                if (MAPSPOT(x, y, 1) != PUSHABLETILE || !tilemap[x][y]) continue;
                static const int dirs[4][3] = { { -1, 0, 0 }, { 1, 0, 180 }, { 0, 1, 90 }, { 0, -1, 270 } };
                for (int k = 0; k < 4 && !found; k++) {
                    const int px = x + dirs[k][0], py = y + dirs[k][1];
                    const int bx = x - dirs[k][0], by = y - dirs[k][1]; // the wall moves there
                    if (tilemap[px][py] || actorat[px][py] || tilemap[bx][by] || actorat[bx][by]) continue;
                    player->tilex = px; player->tiley = py;
                    player->x = ((int32_t)px << TILESHIFT) + TILEGLOBAL / 2;
                    player->y = ((int32_t)py << TILESHIFT) + TILEGLOBAL / 2;
                    player->angle = dirs[k][2];
                    found = true;
                }
            }
        if (!found) { LOG("secret: none to test in this map"); return true; }
    }
    knob_down = t >= 300 && t < 400;
    if (t >= 2500) {
        if (!pwallstate && !pwallpos) FAIL("secret: a click didn't move the pushwall");
        else LOG("secret: a click moved a pushwall (secrets found %d)", gamestate.secretcount);
        return true;
    }
    return false;
}

// The touch test cheat: right and left halves by turns, 20 times each.
static bool s_cheat(uint32_t t, int unused) {
    (void)unused;
    // touch is read once a frame (~80 ms on the board): a tap must last longer than that
    const int tap = t / 320;
    if (tap < 40) {
        fake_touching = t % 320 < 160;
        fake_touch.x = (tap & 1) ? 100 : 380;
        fake_touch.y = 160;
        return false;
    }
    fake_touching = false;
    return t >= 14000;          // "God mode ON" waits for a click (the next step)
}

static bool s_cheat_check(uint32_t t, int unused) {
    (void)t; (void)unused;
    if (!godmode) FAIL("cheat: god mode not on");
    else LOG("cheat: god mode on");
    return true;
}

static bool s_until(uint32_t t, int timeout);
static bool (*until_cond)(void);
static bool s_until(uint32_t t, int timeout) {
    if (until_cond()) return true;
    if (t > (uint32_t)timeout) { FAIL("timeout waiting"); return true; }
    return false;
}

// End the level now as its exit would (the elevator, or the secret one).
static bool s_exit(uint32_t t, int how) {
    (void)t;
    playstate = how;
    LOG("level: E%dL%d done (%s)", gamestate.episode + 1, gamestate.mapon + 1,
        how == ex_secretlevel ? "secret exit" : how == ex_victorious ? "boss killed" : "exit");
    return true;
}

static bool s_die(uint32_t t, int unused) {
    (void)unused;
    if (t == 0) {
        godmode = false;
        gamestate.health = 1;
        TakeDamage(10, NULL);
        LOG("level: died on purpose in E%dL%d (lives %d)", gamestate.episode + 1, gamestate.mapon + 1, gamestate.lives);
    }
    return true;
}

static bool s_log_level(uint32_t t, int unused) {
    (void)t; (void)unused;
    LOG("level: E%dL%d \"%s\" (%d actors, %d doors, %d statics)", gamestate.episode + 1, gamestate.mapon + 1,
        mapheaderseg[gamestate.mapon + 10 * gamestate.episode]->name, 0, doornum,
        (int)(laststatobj - statobjlist));
    return true;
}

#define WAIT(ms)         { s_wait, ms, NULL }
#define CLICK            { s_click, 0, NULL }
#define HOLD(ms)         { s_hold, ms, NULL }
#define SNAP(name)       { s_snap, 0, name }
#define PLAYING(ms)      { s_until_playing, ms, NULL }

static const step_t intro[] = {
    WAIT(2500), SNAP("pg13"), CLICK,
    WAIT(2500), SNAP("title"), CLICK,
    WAIT(2500), SNAP("main-menu"),
    { s_main_menu_to, 0, NULL }, WAIT(300), SNAP("new-game"), CLICK,     // New Game
    WAIT(1200), SNAP("episodes"), CLICK,                                // episode 1
    WAIT(1200), SNAP("difficulty"), CLICK,                              // "Bring 'em on!"
    PLAYING(20000),
};

// in every level
static const step_t level[] = {
    { s_log_level, 0, NULL },
    WAIT(1500), SNAP("level-start"),
    { s_walk, 1500, NULL }, { s_turn, 15, NULL }, WAIT(300), SNAP("turned"),
    { s_fire, 3, NULL }, SNAP("firing"),
    { s_door, 0, NULL }, WAIT(200), SNAP("door"),
    { s_walk, 700, NULL }, WAIT(200), SNAP("through-door"),
};

static const step_t secret[] = { { s_secret, 0, NULL }, WAIT(300), SNAP("secret-wall") };
static const step_t cheat[] = { WAIT(1500), { s_cheat, 0, NULL }, SNAP("god-mode"), CLICK, WAIT(500), { s_cheat_check, 0, NULL } };
static const step_t die[] = { { s_die, 0, NULL }, WAIT(3500), SNAP("died"), PLAYING(30000), WAIT(1000), SNAP("respawned") };

static const step_t next_level[] = {
    WAIT(2500), SNAP("intermission"),
    { s_click_until_playing, 60000, NULL },
};

static const step_t victory[] = {
    WAIT(4000), SNAP("victory"), CLICK, WAIT(4000), SNAP("victory-2"), CLICK,
    WAIT(4000), SNAP("episode-end"), CLICK, WAIT(4000), SNAP("after-end"), CLICK,
    WAIT(4000), SNAP("high-scores"), CLICK, WAIT(4000), SNAP("after-scores"),
};

// The plan, built at start: the level steps for every map in the data, in the order of play.
#define MAXSTEPS 2000
static step_t plan[MAXSTEPS];
static int plan_len;

static void add(const step_t *s, int n) {
    for (int i = 0; i < n && plan_len < MAXSTEPS; i++) plan[plan_len++] = s[i];
}
#define ADD(a) add(a, (int)(sizeof(a) / sizeof(a[0])))

static step_t snapstep(const char *name) { step_t s = { s_snap, 0, name }; return s; }

static void build_plan(void) {
    ADD(intro);
    // Episode 1 in the order of play: L1 (secret exit) -> L10 -> L2 ... L8 -> L9 (boss)
    static const int order[] = { 0, 9, 1, 2, 3, 4, 5, 6, 7, 8 };
    for (unsigned i = 0; i < sizeof(order) / sizeof(order[0]); i++) {
        const int m = order[i];
        if (m == 0) ADD(cheat);     // in the first room: no enemy near to end it early
        ADD(level);
        if (m == 0) ADD(secret);
        if (m == 2) ADD(die);
        step_t ex = { s_exit, m == 0 ? ex_secretlevel : m == 8 ? ex_victorious : ex_completed, NULL };
        plan[plan_len++] = ex;
        if (m == 8) ADD(victory);
        else ADD(next_level);
    }
    // QUIT GAME from the main menu (the last item), confirmed with a click
    static const step_t quit[] = { WAIT(1000), { s_main_menu_to, -1, NULL }, WAIT(300), SNAP("quit-item"), CLICK,
                                   WAIT(1500), SNAP("quit-question"), CLICK, WAIT(5000) };
    ADD(quit);
}

static void script_tick(void) {
    if (step_i >= plan_len) {
        if (step_i == plan_len) { FAIL("script ran out before QUIT GAME"); step_i++; finish(); }
        return;
    }
    const step_t *s = &plan[step_i];
    const uint32_t t = g_ms - step_t0;
    if (s->fn(t, s->arg)) {
        if (s->fn == s_snap) snap(s->note);
        step_i++;
        step_t0 = g_ms + 1;
    }
}

void xb_delay_ms(uint32_t ms) {
    if (ms > 2000) ms = 2000;
    while (ms--) {
        g_ms++;
        tick_knob();
        set_pins();
        input_tick_1ms();
        script_tick();
        if (g_ms > 40u * 60 * 1000) { FAIL("40 simulated minutes: stuck?"); finish(); }
    }
}

static void finish(void) {
    LOG("frames %d, display updates %d, sounds %ld, songs %ld, %u ms simulated", xb_frames, presents,
        sfx_count, music_count, (unsigned)g_ms);
    if (!sfx_count) FAIL("no sound effect played");
    if (!music_count) FAIL("no music played");
    if (failures) { LOG("*** %d failure(s)", failures); exit(1); }
    LOG("OK: title, menus, %s, the end of the episode and QUIT GAME", "every map in the data");
    exit(0);
}

extern int wolf_main(int argc, char *argv[]);

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: %s data.pack shotdir\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    pack_len = ftell(f);
    fseek(f, 0, SEEK_SET);
    // read only, as the printer's flash: a write into the data crashes the test
    pack = mmap(NULL, pack_len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (pack == MAP_FAILED || fread(pack, 1, pack_len, f) != (size_t)pack_len) return 2;
    fclose(f);
    mprotect(pack, pack_len, PROT_READ);
    shot_dir = argv[2];
    set_pins();
    input_init(true);
    build_plan();
    static char arg0[] = "wolf-host";
    static char *args[] = { arg0, 0 };
    wolf_main(1, args);
    FAIL("wolf_main returned");
    finish();
    return 1;
}
