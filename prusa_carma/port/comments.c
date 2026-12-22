/*
 * The commentator: remarks on what the player does, in the HUD's message line (CARMA_PRINTER).
 * The game tells its prat cam about every event worth a face (pratcam.c PratcamEvent()); the
 * printer has no prat cam, so a remark takes the face's place. The game's own headups ("SPLATTER
 * BONUS!") go first: a remark waits until the line is free, and is dropped when that takes long.
 *
 * A line of the display holds 40 characters; plain ASCII (platform/xbuddy/font5x7.h).
 */
#include "carma_tune.h"

#if CARMA_PRINTER

#include "brender.h"
#include "constants.h"
#include "dr_types.h"
#include "globvars.h"
#include "utility.h"

#include "carma_port.h"

#include <stdint.h>

enum { SHOWN_MS = 2600, PAUSE_MS = 3500, WAIT_MS = 2500 };

static const char* const kill[] = {
    "Mind the gap, grandma.",
    "That one had a salina to catch.",
    "He only went out for rolls.",
    "Pavement pizza, extra sauce.",
    "Bury him in an envelope.",
    "He had right of way. HAD.",
    "Now he fits under the door.",
    "Nobody liked him anyway.",
    "Fetch the hose. The long one.",
    "Wipers on, you animal.",
    "One less in the queue at the post.",
    "Get up, you're blocking the salina!",
    "Betalne! Right in the bollocks.",
    "Whiffs like the Prygl in August.",
    "Cajzl, by the way he squealed.",
    "That won't come out of the grille.",
    "He'll be late for his funeral. No, wait.",
    "Shoes still standing. Class.",
    "Tell his wife. Gently. Or honk.",
    "Is that a spleen? Looks like a spleen.",
};
static const char* const more[] = {
    "It's a crossing, not a buffet!",
    "The Capuchins are out of shelves.",
    "Mince. We have mince.",
    "Bulk discount at the crematorium.",
    "Leave some for Olomouc, you pig.",
    "Brno is getting roomier.",
    "The road's wet. It's not water.",
    "Your mum must be so proud.",
    "That's a family ticket.",
};
static const char* const crash[] = {
    "Brno parking, lesson one.",
    "That was a wall, you muppet.",
    "My nan parks better. She's dead.",
    "The wall started it.",
    "Got your licence on the D1, did you?",
    "Steers like a pregnant Zetor.",
    "Insurance? Don't make me piss myself.",
    "Drunk or from Prague?",
    "Love tap, my arse.",
};
static const char* const wasted[] = {
    "Scrap! Eight crowns a kilo.",
    "Cheaper than a divorce.",
    "Send flowers. And a magnet.",
    "He'll be going home by salina.",
};
static const char* const checkpoint[] = {
    "Checkpoint. Want a medal?",
    "Right way for once. Suspicious.",
    "You do know it's a race? Good boy.",
};
static const char* const good[] = {
    "Free shit! Drive on.",
    "Nicked fair and square.",
    "Finders keepers, coroner's weepers.",
};
static const char* const bad[] = {
    "Told you not to lick it.",
    "Well, that was poison.",
    "Serves you right, magpie.",
};
static const char* const hurry[] = {
    "Ten seconds left. Story of your life.",
    "Tick tock. Kill somebody!",
    "Time's nearly up. So is grandad's.",
};
static const char* const fast[] = {
    "Slow down, you'll miss one!",
    "Turany tower, one idiot incoming.",
    "Late for the last night bus?",
};
static const char* const roof[] = {
    "Wheels go at the BOTTOM, boss.",
    "Shiny side up, for fuck's sake.",
    "On your back like a drunk beetle.",
};

#define LINES(TABLE) { TABLE, sizeof(TABLE) / sizeof(TABLE[0]) }
enum { KILL, MORE, CRASH, WASTED, CHECKPOINT, GOOD, BAD, HURRY, FAST, ROOF, KINDS, NONE = KINDS };
static const struct {
    const char* const* lines;
    unsigned n;
} remarks[KINDS] = { LINES(kill), LINES(more), LINES(crash), LINES(wasted), LINES(checkpoint), LINES(good), LINES(bad),
    LINES(hurry), LINES(fast), LINES(roof) };

static uint8_t next[KINDS]; /* the line each kind is at: all are heard before one comes again */
static uint8_t waiting = NONE;
static uint32_t waiting_until, line_free, next_remark;

/* A headup of the game's (displays.c, printer_view.c). What it says within a frame goes in one line,
 * as far as it fits: a kill is "+20", then "SPLATTER BONUS!", then "350 credits". */
void carma_headup_text(const char* text, int lifetime_ms) {
    static char line[64 + 1]; /* xb_game_io.h XGIO_MESSAGE_MAX */
    static uint32_t line_time;
    const uint32_t now = GetTotalTime();
    unsigned n = 0, more = 0;

    lifetime_ms = lifetime_ms > 0 ? lifetime_ms : 2000;
    if (now + (uint32_t)lifetime_ms > line_free) {
        line_free = now + (uint32_t)lifetime_ms;
    }
    while (text[more] != '\0') {
        more++;
    }
    if (now == line_time) {
        while (line[n] != '\0') {
            n++;
        }
        if (n + 2 + more >= sizeof(line)) {
            n = 0;
        } else if (n != 0) {
            line[n++] = ' ';
            line[n++] = ' ';
        }
    }
    line_time = now;
    while (*text != '\0' && n < sizeof(line) - 1) {
        line[n++] = *text++;
    }
    line[n] = '\0';
    carma_hud_message(line, lifetime_ms);
}

static void remark(unsigned kind) {
    const uint32_t now = GetTotalTime();
    if (waiting != NONE && now <= waiting_until && kind != WASTED && kind != MORE) {
        return; /* the first one it is; the two best events push in */
    }
    waiting = (uint8_t)kind;
    waiting_until = now + WAIT_MS;
}

void carma_comment(int event) {
    switch (event) {
    case kPratcam_killed_one_ped:
        remark(KILL);
        break;
    case kPratcam_killed_lots_of_peds:
        remark(MORE);
        break;
    case kPratcam_opponent_wasted:
        remark(WASTED);
        break;
    case kPratcam_checkpoint:
        remark(CHECKPOINT);
        break;
    case kPratcam_good_powerup:
    case kPratcam_points_or_time:
        remark(GOOD);
        break;
    case kPratcam_bad_powerup:
        remark(BAD);
        break;
    default:
        if (event >= kPratcam_big_hit_behind && event <= kPratcam_big_hit_right) {
            remark(CRASH);
        }
    }
}

/* 1 when `on` has just begun; *was: what it was a frame ago */
static int begins(uint8_t* was, int on) {
    const int now = on && !*was;
    *was = (uint8_t)on;
    return now;
}

/* Once a frame (printer_view.c carma_hud_update()) */
void carma_comment_frame(int time_left_ms, int mph, int on_roof) {
    static uint8_t hurried, sped, rolled;
    const uint32_t now = GetTotalTime();

    if (begins(&hurried, time_left_ms < 10000 && time_left_ms > 0 && gCountdown == 0)) {
        remark(HURRY);
    }
    if (begins(&sped, mph > 110)) {
        remark(FAST);
    }
    if (begins(&rolled, on_roof)) {
        remark(ROOF);
    }
    if (waiting == NONE || now < line_free || now < next_remark) {
        return;
    }
    if (now <= waiting_until) {
        /* the first line of a kind depends on when it happens, the rest follow in order */
        const unsigned n = remarks[waiting].n;
        if (next[waiting] == 0) {
            next[waiting] = (uint8_t)(1 + now / 40 % n);
        }
        carma_hud_message(remarks[waiting].lines[next[waiting] - 1], SHOWN_MS);
        next[waiting] = (uint8_t)(next[waiting] % n + 1);
        next_remark = now + SHOWN_MS + PAUSE_MS;
    }
    waiting = NONE;
}

#endif
