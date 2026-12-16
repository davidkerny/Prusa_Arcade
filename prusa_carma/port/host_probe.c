/*
 * The PC test's look into the game: carma_probe_frame() after every presented frame,
 * carma_probe_report() at each script "mem" step (port/plat_host.c):
 *
 *   game TAG: kills K/T, gibs G frames (max M at once), blood skids S frames (max B),
 *             bloody wheels W frames, damage D
 *
 * since the previous report: kills = the HUD's counter (total); gibs = frames with pieces of a
 * pedestrian in the air (gPed_gibs, BurstPedestrian); blood skids = frames with blood trails on
 * the road (skid marks with GIBSMEAR, laid by wheels that ran over a pedestrian:
 * BloodyWheels); bloody wheels = frames with blood left on the player's tyres; damage = the
 * player car's damage units now (0-99 each, 12 units). That is the blood Kerny wants to see
 * (HANDOFF.md, Decisions). Then, for the flash budget (HANDOFF.md, phase C):
 *
 *   models TAG: M prepared models, G groups, F faces, V vertices, E edges, B bytes
 *
 * over every model in BRender's registry with prepared (v11) data. Reads only.
 */
#include "brender.h"
#include "formats.h" /* BRender core/fw/ddi: struct v11model */
#include "dr_types.h"
#include "globvars.h"

#include "carma_tune.h"

#include <stdio.h>
#include <string.h>

extern int gTotal_peds;       /* pedestrn.c */
extern tPed_gib gPed_gibs[30]; /* pedestrn.c */
extern tSkid gSkids[CARMA_SKIDS]; /* skidmark.c */

static unsigned gib_frames, gib_max, skid_frames, skid_max, wheel_frames;

void carma_probe_frame(void) {
    const tCar_spec* car = &gProgram_state.current_car;
    unsigned gibs = 0, skids = 0, i;

    for (i = 0; i < sizeof(gPed_gibs) / sizeof(gPed_gibs[0]); i++) {
        if (gPed_gibs[i].size >= 0 && gPed_gibs[i].actor != NULL) {
            gibs++;
        }
    }
    for (i = 0; i < sizeof(gSkids) / sizeof(gSkids[0]); i++) {
        const br_actor* a = gSkids[i].actor;
        if (a != NULL && a->render_style != BR_RSTYLE_NONE && a->material != NULL
            && a->material->identifier != NULL && strstr(a->material->identifier, "GIBSMEAR") != NULL) {
            skids++;
        }
    }
    gib_frames += gibs != 0;
    skid_frames += skids != 0;
    if (gibs > gib_max) {
        gib_max = gibs;
    }
    if (skids > skid_max) {
        skid_max = skids;
    }
    for (i = 0; i < 4; i++) {
        if (car->blood_remaining[i] > 0.f) {
            wheel_frames++;
            break;
        }
    }
}

void carma_probe_report(const char* tag) {
    const tCar_spec* car = &gProgram_state.current_car;
    unsigned damage = 0;
    int j;

    for (j = 0; j < 12; j++) {
        damage += (unsigned)car->damage_units[j].damage_level;
    }
    printf("game %s: kills %d/%d, gibs %u frames (max %u at once), blood skids %u frames (max %u), "
           "bloody wheels %u frames, damage %u\n",
        tag, gProgram_state.peds_killed, gTotal_peds, gib_frames, gib_max, skid_frames, skid_max,
        wheel_frames, damage);
    gib_frames = gib_max = skid_frames = skid_max = wheel_frames = 0;
}

typedef struct {
    unsigned models, groups, faces, vertices, edges, bytes;
} model_sum_t;

static br_uint_32 BR_CALLBACK sum_model(br_model* model, void* arg) {
    model_sum_t* t = arg;
    const struct v11model* m = model->prepared;
    int g;

    if (m == NULL) {
        return 0;
    }
    t->models++;
    t->groups += m->ngroups;
    t->bytes += (unsigned)m->size;
    for (g = 0; g < m->ngroups; g++) {
        t->faces += m->groups[g].nfaces;
        t->vertices += m->groups[g].nvertices;
        t->edges += m->groups[g].nedges;
    }
    return 0;
}

void carma_probe_models(const char* tag) {
    model_sum_t t = { 0 };
    BrModelEnum(NULL, sum_model, &t);
    printf("models %s: %u prepared models, %u groups, %u faces, %u vertices, %u edges, %u bytes\n", tag,
        t.models, t.groups, t.faces, t.vertices, t.edges, t.bytes);
}
