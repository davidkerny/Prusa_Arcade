/*
 * The PC test's random driver (carmahost --monkey SEED --race-frames N [--endless], after the
 * script has started the race): a race driven only with what the printer has (port/xb_game.c:
 * throttle, brake, steering, handbrake, recovery, repair), pressed at random through the game's
 * own key map. The placement profiles of the printer's image (which blocks and static variables a
 * race writes, which functions it enters: HANDOFF.md, phase C) are only as good as the drives they
 * come from; a few of these take a race where no written script goes.
 *
 * Every 400 frames or so the car is put down at another node of the opponents' path network, so
 * that a drive sees all of the track. --endless: the clock never runs out.
 */
#include "brender.h"
#include "constants.h"
#include "dr_types.h"
#include "globvars.h"

#include "carma_port.h"

#include <stdio.h>
#include <string.h>

extern tU8 gScan_code[123][2]; /* pc-all/allsys.c */
extern int gKey_mapping[67];   /* input.c */

unsigned carma_monkey_seed;    /* 0: off */
unsigned carma_monkey_frames = 3000;
int carma_monkey_endless;

static uint32_t state, start_frame;
static int pedal, pedal_left, steer, steer_left, brake_left, repair_left;

static unsigned rnd(unsigned n) { /* not the game's: its numbers stay what they are */
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state % n;
}

static void press(uint32_t keys[8], int slot) {
    int key = gKey_mapping[slot];
    unsigned scan;
    if (key < 0 || key >= 123) {
        return;
    }
    scan = gScan_code[key][0] != 0 ? gScan_code[key][0] : gScan_code[key][1];
    keys[scan >> 5] |= 1u << (scan & 31);
}

static void move_car(void) {
    tCar_spec* car = &gProgram_state.current_car;
    int n = gProgram_state.AI_vehicles.number_of_path_nodes;
    br_vector3* v;
    if (n <= 0 || car->car_master_actor == NULL) {
        return;
    }
    v = (br_vector3*)&car->car_master_actor->t.t.mat.m[3][0];
    BrVector3Copy(v, &gProgram_state.AI_vehicles.path_nodes[rnd((unsigned)n)].p);
    v->v[1] += BR_SCALAR(0.3);
    BrVector3Set(&car->v, 0.f, 0.f, 0.f);
    BrVector3Set(&car->omega, 0.f, 0.f, 0.f);
}

/* The keys of the next frame; 1 when the drive is over */
int carma_monkey_keys(uint32_t keys[8]) {
    unsigned frame;
    memset(keys, 0, 8 * sizeof(keys[0]));
    if (state == 0) {
        state = carma_monkey_seed * 2654435761u | 1u;
        start_frame = carma_frame_count;
        printf("monkey %u: drives from frame %u for %u frames\n", carma_monkey_seed, start_frame, carma_monkey_frames);
    }
    frame = carma_frame_count - start_frame;
    if (carma_monkey_endless && gTimer < 20000) {
        gTimer = 20000;
    }
    if (frame > 100 && rnd(400) == 0) {
        move_car();
    }
    if (--pedal_left <= 0) {
        unsigned r = rnd(100);
        pedal = r < 72 ? 1 : r < 90 ? -1 : 0;
        pedal_left = 5 + (int)rnd(pedal == 1 ? 90 : 25);
    }
    if (--steer_left <= 0) {
        unsigned r = rnd(100);
        steer = r < 25 ? -1 : r < 50 ? 1 : 0;
        steer_left = 1 + (int)rnd(12);
    }
    if (brake_left > 0) {
        brake_left--;
    } else if (rnd(60) == 0) {
        brake_left = 1 + (int)rnd(12);
    }
    if (repair_left > 0) {
        repair_left--;
    } else if (rnd(250) == 0) {
        repair_left = 1 + (int)rnd(30);
    }
    if (pedal != 0) {
        press(keys, pedal > 0 ? 48 : 49); /* the slots of port/xb_game.c */
    }
    if (steer != 0) {
        press(keys, steer < 0 ? 46 : 47);
    }
    if (brake_left > 0) {
        press(keys, 53);
    }
    if (repair_left > 0) {
        press(keys, KEYMAP_REPAIR);
    }
    if (rnd(300) == 0) {
        press(keys, KEYMAP_RECOVERY);
    }
    return frame >= carma_monkey_frames;
}
