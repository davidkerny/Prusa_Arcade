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
 *
 * --play WHAT, in place of the random events, makes sure of what those may miss: "powerups" gets every
 * power-up of the list in turn, runs somebody over with it, hits an opponent with it, and loses it again;
 * "laps", "peds" and "cars" win the race that way; "water" throws the player's car and the opponent's into the
 * track's water by turns; "chase" has an opponent pursue the player that never counts as seen (it drives without
 * physics, as those far away do) and now and then follows a path that does not exist.
 *
 * Every frame of every drive: no car's place, speed or spin may be something else than a number.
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

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern tU8 gScan_code[123][2]; /* pc-all/allsys.c */
extern int gKey_mapping[67];   /* input.c */

extern int gFace_num__car;                  /* car.c */
extern int gNumber_of_powerups;             /* powerup.c, these three */
extern tPowerup* gPowerup_array;
extern tPowerup_live* gPowerup_live;
extern tPedestrian_data* gPedestrian_array; /* pedestrn.c */
extern int gPed_count;
extern int gTotal_peds;
extern int gCheckpoint, gCheckpoint_count, gLap, gTotal_laps; /* globvars.c */

unsigned carma_monkey_seed;    /* 0: off */
unsigned carma_monkey_frames = 3000;
int carma_monkey_endless;
unsigned carma_massacre; /* --massacre N, a scripted drive for looking at blood: 0 off, else the car is
                            thrown at a pedestrian every N frames */

const char* carma_monkey_play; /* --play: NULL, "powerups", "laps", "peds", "cars", "water" or "chase" */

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

/* A car to a place, moving at speed (m/s) along dir (any length, or NULL) */
static void put_this_car(tCar_spec* car, const br_vector3* place, float up, const br_vector3* dir, float speed) {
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

static void put_car(const br_vector3* place, float up, const br_vector3* dir, float speed) {
    put_this_car(&gProgram_state.current_car, place, up, dir, speed);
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

/* Every power-up in turn, twice over: 20 frames each */
static void play_powerups(unsigned frame) {
    static int got;
    const unsigned turn = frame / 20, step = frame % 20;
    if (turn >= 2 * (unsigned)gNumber_of_powerups) {
        if (turn == 2 * (unsigned)gNumber_of_powerups && step == 0) {
            printf("powerups: all %d got and lost\n", gNumber_of_powerups);
        }
        return;
    }
    if (step == 0) {
        got = GotPowerup(&gProgram_state.current_car, (int)(turn % (unsigned)gNumber_of_powerups));
    } else if (step == 4) {
        if (turn < (unsigned)gNumber_of_powerups) {
            throw_at_pedestrian();
        } else {
            throw_at_opponent();
        }
    } else if (step == 16 && got >= 0 && gPowerup_live[got].got_time != 0) {
        if (gPowerup_array[got].type == ePowerup_timed) {
            gPowerup_live[got].lose_time = GetTotalTime(); /* its time is up */
        } else {
            LosePowerup(&gPowerup_array[got]); /* as another of its kind makes it */
        }
    }
}

/* The race won */
static void play_finish(unsigned frame) {
    const tCar_spec* car = GetCarSpec(eVehicle_opponent, 0);
    if (frame < 60 || gRace_finished) {
        return;
    }
    if (strcmp(carma_monkey_play, "cars") == 0) {
        if (frame == 60) {
            DamageUnit2((tCar_spec*)car, eDamage_engine, 99);
        }
    } else if (frame % 30 == 0) {
        if (strcmp(carma_monkey_play, "laps") == 0) {
            through_checkpoint();
        } else {
            if (frame == 60) {
                gProgram_state.peds_killed = gTotal_peds - 3; /* the last three of the town */
            }
            throw_at_pedestrian();
        }
    }
}

/* Into the water by turns, the player's car and the opponent's beside it: every 40 frames, from just above the
 * surface, fast. The places are found once, by looking down on the track from above. */
static void play_water(unsigned frame) {
    static br_vector3 places[64];
    static int found = -1, frames, most;
    const tTrack_spec* t = &gProgram_state.track_spec;
    int n = 0, i;
    if (found < 0) {
        const int nx = t->ncolumns_x * 8, nz = t->ncolumns_z * 8;
        int seen = 0;
        found = 0;
        DisablePlingMaterials(); /* or the rays go through water */
        for (i = 0; i < nx * nz; i++) {
            br_vector3 from, down, normal;
            br_material* material = NULL;
            br_scalar d;
            BrVector3Set(&from, t->origin_x + ((float)(i % nx) + 0.5f) * t->column_size_x / 8.f, 100.f,
                t->origin_z + ((float)(i / nx) + 0.5f) * t->column_size_z / 8.f);
            BrVector3Set(&down, 0.f, -200.f, 0.f);
            FindFace(&from, &down, &normal, &d, &material);
            if (d < 100.f && material != NULL && material->identifier != NULL && material->identifier[0] == '!') {
                from.v[1] -= 200.f * d;
                seen++;
                if (found < (int)COUNT_OF(places)) {
                    places[found++] = from;
                } else if (rnd((unsigned)seen) < COUNT_OF(places)) {
                    places[rnd(COUNT_OF(places))] = from;
                }
            }
        }
        EnablePlingMaterials();
        printf("water: %d of %d places looked at, the first %.2f %.2f %.2f\n", seen, nx * nz,
            (double)places[0].v[0], (double)places[0].v[1], (double)places[0].v[2]);
    }
    for (i = 0; i < CARMA_SPLASHES; i++) {
        n += (gSplash_flags >> i) & 1u;
    }
    frames += n > 0;
    if (n > most) {
        most = n;
        printf("water: frame %u, %d splashes\n", frame, n);
    }
    if (found > 0 && frame % 40 == 0) {
        const br_vector3* p = &places[rnd((unsigned)found)];
        br_vector3 beside = *p, dir;
        BrVector3Set(&dir, (float)rnd(200) - 99.5f, -20.f - (float)rnd(60), (float)rnd(200) - 99.5f);
        put_car(p, 0.1f, &dir, 10.f + (float)rnd(20));
        if (gProgram_state.AI_vehicles.number_of_opponents > 0) {
            beside.v[0] += 0.5f;
            put_this_car(GetCarSpec(eVehicle_opponent, 0), &beside, 0.1f, &dir, 10.f + (float)rnd(20));
        }
    }
    if (frame + 1 == carma_monkey_frames) {
        printf("water: splashes in %d frames, at most %d in one\n", frames, most);
    }
}

/* An opponent far away drives without physics (opponent.c, "cheating"); with nothing counting as seen it does so
 * next to the player too, and gets to the end of its line of sight again and again. */
static void play_chase(unsigned frame) {
    extern br_scalar gIn_view_distance; /* opponent.c */
    static const tS16 nowhere[] = { -1, 0, 9999, 14999, 15024, 19999, 20009, 32767 };
    tOpponent_spec* oppo = &gProgram_state.AI_vehicles.opponents[0];
    static int near, lost;
    if (gProgram_state.AI_vehicles.number_of_opponents == 0 || oppo->car_spec == NULL) {
        return;
    }
    gIn_view_distance = 0.f;
    oppo->finished_for_this_race = 0;
#ifndef __arm__ /* nobody plays in the printer's ELF, and so it still gives the released 0.0.13 to the byte */
    static int line;
    OPPO_LIVE(oppo->index).psyche.grudge_against_player = 100; /* below 15 it gives up at once */
    line += oppo->cheating && oppo->follow_path_data.section_no == 10000;
    if (frame + 1 == carma_monkey_frames) {
        printf("chase: %d frames along the line of sight\n", line);
        if (line == 0) {
            printf("*** chase: no line of sight\n");
            exit(1);
        }
    }
#endif
    if (frame % 100 == 50) {
        NewObjective(oppo, eOOT_pursue_and_twat, &gProgram_state.current_car);
    }
    if (oppo->cheating && oppo->player_to_oppo_d < 5.f) {
        near++;
    }
    if (frame > 300 && frame % 40 == 0) {
        oppo->follow_path_data.section_no = nowhere[lost++ % (int)COUNT_OF(nowhere)];
    }
    if (frame + 1 == carma_monkey_frames) {
        printf("chase: %d frames without physics near the player, %d paths to nowhere\n", near, lost);
    }
}

static float fastest, wildest;

static void most(void) {
    printf("cars: at most %.1f m/s and %.1f rad/s\n", (double)fastest, (double)wildest);
}

static void numbers(const char* whose, const tCar_spec* car) {
    float sum = 0.f, v, omega;
    int i, j;
    if (car == NULL || car->car_master_actor == NULL) {
        return;
    }
    v = BrVector3Length(&car->v);
    omega = BrVector3Length(&car->omega);
    if (fastest == 0.f) {
        atexit(most);
    }
    fastest = v > fastest ? v : fastest > 1e-6f ? fastest : 1e-6f;
    wildest = omega > wildest ? omega : wildest;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            sum += fabsf(car->car_master_actor->t.t.mat.m[i][j]);
        }
    }
    for (j = 0; j < 3; j++) {
        sum += fabsf(car->v.v[j]) + fabsf(car->omega.v[j]);
    }
    if (!(sum < 1e6f)) {
        printf("*** %s at frame %u: not a number in its place, speed or spin (%f)\n", whose, carma_frame_count, (double)sum);
        fflush(stdout);
        abort();
    }
}

static void event(void) {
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
    if (gProgram_state.current_car.car_master_actor != NULL) {
        int i;
        numbers("the player's car", &gProgram_state.current_car);
        for (i = 0; i < gProgram_state.AI_vehicles.number_of_opponents; i++) {
            numbers("an opponent's car", gProgram_state.AI_vehicles.opponents[i].car_spec);
        }
    }
    if (gProgram_state.current_car.car_master_actor == NULL) {
        /* the race is not there yet */
    } else if (carma_monkey_play != NULL) {
        if (strcmp(carma_monkey_play, "powerups") == 0) {
            play_powerups(frame);
        } else if (strcmp(carma_monkey_play, "water") == 0) {
            play_water(frame);
        } else if (strcmp(carma_monkey_play, "chase") == 0) {
            play_chase(frame);
        } else {
            play_finish(frame);
        }
    } else if (frame > 100 && rnd(30) == 0) {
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
