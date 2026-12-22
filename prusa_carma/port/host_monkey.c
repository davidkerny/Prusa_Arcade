/*
 * The PC test's random driver (carmahost --monkey SEED --race-frames N [--endless], after the
 * script has started the race): a race driven only with what the printer has (port/xb_game.c:
 * throttle, brake, steering, handbrake, recovery, repair), pressed at random through the game's
 * own key map. The placement profiles of the printer's image (which blocks and static variables a
 * race writes, which functions it enters: HANDOFF.md, phase C) are only as good as the drives they
 * come from; a few of these take a race where no written script goes.
 *
 * Keys alone meet few of a race's events, so that a drive helps them along: every now and then the
 * car is put down at another node of the opponents' path network (all of the track gets seen), thrown
 * at a pedestrian, at an opponent or through a checkpoint, gets a power-up of the game's list as from
 * a barrel, or credits for repairs and recoveries, a part of it or of an opponent's breaks (smoke, fire,
 * oil, a wreck), or it falls into a special volume (water). --endless: the clock never runs out and the last
 * checkpoint of the last lap is left alone.
 */
#include "brender.h"
#include "constants.h"
#include "crush.h"
#include "depth.h"
#include "dr_types.h"
#include "globvars.h"
#include "globvrbm.h"
#include "opponent.h"
#include "pedestrn.h"
#include "powerup.h"
#include "spark.h"

#include "carma_port.h"

#include <stdio.h>
#include <string.h>

extern tU8 gScan_code[123][2]; /* pc-all/allsys.c */
extern int gKey_mapping[67];   /* input.c */

extern int gFace_num__car;                  /* car.c */
extern int gNumber_of_powerups;             /* powerup.c */
extern tPedestrian_data* gPedestrian_array; /* pedestrn.c */
extern int gPed_count;
extern int gCheckpoint, gCheckpoint_count, gLap, gTotal_laps; /* globvars.c */

unsigned carma_monkey_seed;    /* 0: off */
unsigned carma_monkey_frames = 3000;
int carma_monkey_endless;
unsigned carma_massacre; /* --massacre N, a scripted drive for looking at blood: 0 off, else the car is
                            thrown at a pedestrian every N frames */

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

/* The player's car to a place, moving at speed (m/s) along dir (any length, or NULL) */
static void put_car(const br_vector3* place, float up, const br_vector3* dir, float speed) {
    tCar_spec* car = &gProgram_state.current_car;
    br_vector3* v = (br_vector3*)&car->car_master_actor->t.t.mat.m[3][0];
    BrVector3Copy(v, place);
    v->v[1] += up;
    /* where the physics takes the car from in the next frame (car.c InterpolateCars, controls.c) */
    car->old_frame_mat = car->oldmat = car->car_master_actor->t.t.mat;
    BrVector3Scale((br_vector3*)car->oldmat.m[3], v, WORLD_SCALE);
    car->box_face_ref = gFace_num__car - 2; /* the faces around it: not these any more */
    BrVector3Set(&car->v, 0.f, 0.f, 0.f);
    BrVector3Set(&car->omega, 0.f, 0.f, 0.f);
    if (dir != NULL) {
        BrVector3Normalise(&car->v, dir);
        BrVector3Scale(&car->v, &car->v, speed);
    }
}

static void move_car(void) {
    int n = gProgram_state.AI_vehicles.number_of_path_nodes;
    if (n > 0) {
        put_car(&gProgram_state.AI_vehicles.path_nodes[rnd((unsigned)n)].p, 0.3f, NULL, 0.f);
    }
}

/* ... a little way off a target, thrown at it */
static void throw_at(const br_vector3* target) {
    br_vector3 from = *target, dir;
    unsigned side = rnd(4);
    from.v[side & 1 ? 0 : 2] += side & 2 ? 0.7f : -0.7f;
    BrVector3Sub(&dir, target, &from);
    put_car(&from, 0.05f, &dir, 5.f + (float)rnd(35));
}

static void throw_at_pedestrian(void) {
    int i;
    for (i = 0; i < 20 && gPed_count > 0; i++) {
        const tPedestrian_data* ped = &gPedestrian_array[rnd((unsigned)gPed_count)];
        if (ped->actor != NULL && ped->hit_points > 0 && ped->pos.v[1] < 500.f) { /* above: put away */
            throw_at(&ped->pos);
            if (carma_massacre != 0) {
                printf("massacre frame %u: pedestrian %d at %.2f %.2f %.2f\n", carma_frame_count, (int)(ped - gPedestrian_array),
                    (double)ped->pos.v[0], (double)ped->pos.v[1], (double)ped->pos.v[2]);
            }
            return;
        }
    }
}

static void throw_at_opponent(void) {
    int n = gProgram_state.AI_vehicles.number_of_opponents;
    if (n > 0) {
        throw_at(&GetCarSpec(eVehicle_opponent, (int)rnd((unsigned)n))->car_master_actor->t.t.translate.t);
    }
}

static void through_checkpoint(void) {
    tCar_spec* car = &gProgram_state.current_car;
    const tCheckpoint* c;
    br_vector3 middle, n;
    int i = rnd(4) == 0 ? (int)rnd((unsigned)gCurrent_race.check_point_count) : gCheckpoint - 1;
    int k;
    if (i < 0 || i >= gCurrent_race.check_point_count || gCurrent_race.checkpoints[i].quad_count < 1
        || (carma_monkey_endless && i + 1 == gCheckpoint_count && gLap >= gTotal_laps)) {
        return;
    }
    c = &gCurrent_race.checkpoints[i];
    for (k = 0; k < 3; k++) {
        middle.v[k] = (c->vertices[0][0].v[k] + c->vertices[0][2].v[k]) * 0.5f;
    }
    BrVector3Copy(&n, &c->normal[0]);
    put_car(&middle, 0.f, &n, 15.f);
    /* the way of the last frame, which CheckCheckpoints() looks at, goes through it */
    for (k = 0; k < 3; k++) {
        car->old_frame_mat.m[3][k] = middle.v[k] - 0.2f * n.v[k];
        car->car_master_actor->t.t.mat.m[3][k] = middle.v[k] + 0.2f * n.v[k];
    }
}

/* A part of the player's or an opponent's car breaks: from smoke to an oil spill and a wreck */
static void break_part(void) {
    int n = gProgram_state.AI_vehicles.number_of_opponents;
    tCar_spec* car = &gProgram_state.current_car;
    if (n > 0 && rnd(2) == 0) {
        car = GetCarSpec(eVehicle_opponent, (int)rnd((unsigned)n));
    }
    DamageUnit2(car, (int)rnd(eDamage_type_count), 10 + (int)rnd(90));
    if (rnd(2) == 0) {
        ConditionalSmokeColumn(car, (int)rnd(eDamage_type_count), (int)rnd(3));
    }
}

/* The car into the middle of a special volume: water, acid, a bad bit of road */
static void into_volume(void) {
    int n = gProgram_state.special_volume_count;
    if (n > 0) {
        const tSpecial_volume* v = &gProgram_state.special_volumes[rnd((unsigned)n)];
        put_car((const br_vector3*)&v->mat.m[3][0], 0.f, NULL, 0.f);
    }
}

/* A coordinate of a spark's end: mostly about the window, now and then as far as ends close to the
 * camera's plane get */
static float far_out(int size) {
    float v = (float)((int)rnd((unsigned)size + 80) - size / 2 - 40);
    return rnd(4) == 0 ? v * (float)(1u << rnd(24)) : v;
}

/* Puffs of smoke and sparks across the picture's edges, which a drive meets rarely: nothing of them may
 * touch what is beside the window (printer_view.c has guards there for the sanitizer) */
static void draw_at_edges(void) {
    int i;
    for (i = 0; i < 8; i++) {
        br_vector3 p, q;
        const float r = 1.f + (float)rnd(400) / 10.f;
        const float aspect = 0.8f + (float)rnd(16) / 10.f;
        p.v[0] = (float)((int)rnd((unsigned)gRender_screen->width + 80) - gRender_screen->width / 2 - 40);
        p.v[1] = (float)((int)rnd((unsigned)gRender_screen->height + 80) - gRender_screen->height / 2 - 40);
        p.v[2] = (float)rnd(100) / 100.f;
        SmokeCircle(&p, (float)(int)r, 0.01f, 0.5f, aspect, gRender_screen, gDepth_buffer, gBlack_smoke_shade_table);
        BrVector3Set(&p, far_out(gRender_screen->width), far_out(gRender_screen->height), 0.5f);
        BrVector3Set(&q, far_out(gRender_screen->width), far_out(gRender_screen->height), 0.1f);
        DrawLine2D(&p, &q, gRender_screen, gDepth_buffer, 1.f, gAcid_shade_table);
    }
}

static void event(void) {
    if (gProgram_state.current_car.car_master_actor == NULL) {
        return;
    }
    switch (rnd(16)) {
    case 0:
    case 1:
        move_car();
        break;
    case 2:
    case 3:
        throw_at_pedestrian();
        break;
    case 4:
        throw_at_opponent();
        break;
    case 5:
        through_checkpoint();
        break;
    case 6:
        gProgram_state.credits_earned += 3000;
        break;
    case 7:
    case 8:
        break_part();
        break;
    case 9:
        into_volume();
        break;
    case 10:
        TotallyRepairCar();
        break;
    default:
        GotPowerup(&gProgram_state.current_car, (int)rnd((unsigned)gNumber_of_powerups));
        break;
    }
}

void carma_massacre_frame(void) {
    static unsigned n;
    if (state == 0) {
        state = 2654435761u;
    }
    if (n++ % carma_massacre == carma_massacre - 1) {
        throw_at_pedestrian();
    }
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
    if (frame > 100 && rnd(30) == 0) {
        event();
    }
    if (frame > 100 && frame < 1100) {
        draw_at_edges();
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
