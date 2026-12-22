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
#include "carma_port.h"
#if CARMA_PRINTER
#include "displays.h"
#include "graphics.h" /* gFonts */
#include "powerup.h"
#endif

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int gTotal_peds;       /* pedestrn.c */
extern tPed_gib gPed_gibs[CARMA_GIBS]; /* pedestrn.c */
extern tSkid gSkids[CARMA_SKIDS]; /* skidmark.c */

static unsigned gib_frames, gib_max, skid_frames, skid_max, wheel_frames, probe_frames;
extern int gFace_num__car; /* car.c: +1 each time the collision face list starts again */
static int face_num_last, box_max;

/* the most faces one car's box holds in the collision face list (car.c; CARMA_FACE_LIST must
 * hold the biggest box, else that car's faces are cut short) */
static void box_faces(const tCar_spec* c) {
    if (c != NULL && c->box_face_end - c->box_face_start > box_max) {
        box_max = c->box_face_end - c->box_face_start;
    }
}

static void ped_fields_frame(void);
static void draw_materials_frame(void);

void carma_probe_frame(void) {
    const tCar_spec* car = &gProgram_state.current_car;
    unsigned gibs = 0, skids = 0, i;

    ped_fields_frame();
    draw_materials_frame();
    probe_frames++;
    box_faces(car);
    for (i = 0; i < (unsigned)gCurrent_race.number_of_racers && i < 6; i++) {
        box_faces(gCurrent_race.opponent_list[i].car_spec);
    }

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

/* The pedestrian array's fields a race changes (MEETINGS.md, the compact pedestrian state): a
 * copy at the race start, compared after every frame; each report gives the byte offsets any
 * pedestrian has differed in since the race start ("pedfields TAG: changed OFF-OFF ...";
 * offsets of tPedestrian_data, dr_types.h). */
extern int gPed_count;                      /* pedestrn.c */
extern tPedestrian_data* gPedestrian_array; /* pedestrn.c */
static unsigned char* ped_copy;
static int ped_copy_count;
static unsigned char ped_changed[sizeof(tPedestrian_data)]; /* since the race start, every frame */

static void ped_fields_frame(void) {
    const unsigned char* now = (const unsigned char*)gPedestrian_array;
    int i, j;

    if (ped_copy == NULL || gPedestrian_array == NULL) {
        return;
    }
    for (i = 0; i < ped_copy_count; i++) {
        for (j = 0; j < (int)sizeof(tPedestrian_data); j++) {
            ped_changed[j] |= now[i * sizeof(tPedestrian_data) + j] != ped_copy[i * sizeof(tPedestrian_data) + j];
        }
    }
}

void carma_probe_race_start(void) {
    free(ped_copy);
    ped_copy = NULL;
    ped_copy_count = 0;
    memset(ped_changed, 0, sizeof(ped_changed));
    if (gPedestrian_array != NULL && gPed_count > 0) {
        ped_copy = malloc(sizeof(tPedestrian_data) * gPed_count);
        if (ped_copy != NULL) {
            memcpy(ped_copy, gPedestrian_array, sizeof(tPedestrian_data) * gPed_count);
            ped_copy_count = gPed_count;
        }
    }
}

static void ped_fields_report(const char* tag) {
    const unsigned char* changed = ped_changed;
    int i, j, start = -1;

    if (ped_copy == NULL || gPedestrian_array == NULL) {
        return;
    }
    ped_fields_frame();
    for (i = j = 0; j < (int)sizeof(tPedestrian_data); j++) {
        i += changed[j];
    }
    printf("pedfields %s (%d of %d B a pedestrian, %d pedestrians): changed", tag, i, (int)sizeof(tPedestrian_data), ped_copy_count);
    for (j = 0; j <= (int)sizeof(tPedestrian_data); j++) {
        int c = j < (int)sizeof(tPedestrian_data) && changed[j];
        if (c && start < 0) {
            start = j;
        } else if (!c && start >= 0) {
            printf(" 0x%02x-0x%02x", start, j - 1);
            start = -1;
        }
    }
    printf("\n");
}

void carma_probe_report(const char* tag) {
    const tCar_spec* car = &gProgram_state.current_car;
    unsigned damage = 0;
    int j;

    ped_fields_report(tag);

    for (j = 0; j < 12; j++) {
        damage += (unsigned)car->damage_units[j].damage_level;
    }
    printf("game %s: kills %d/%d, gibs %u frames (max %u at once), blood skids %u frames (max %u), "
           "bloody wheels %u frames, damage %u, face list full %d times in %u frames (a car's box up to %d faces)\n",
        tag, gProgram_state.peds_killed, gTotal_peds, gib_frames, gib_max, skid_frames, skid_max,
        wheel_frames, damage, gFace_num__car - face_num_last, probe_frames, box_max);
    gib_frames = gib_max = skid_frames = skid_max = wheel_frames = probe_frames = 0;
    box_max = 0;
    face_num_last = gFace_num__car;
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
        t->faces += carma_group(m, g)->nfaces;
        t->vertices += carma_group(m, g)->nvertices;
        t->edges += carma_group(m, g)->nedges;
    }
    return 0;
}

#ifdef CARMA_SCRATCH_STATS
/* the biggest group softrend drew since the last report (v1model.c V1Faces_ScratchAllocate):
 * "scratch TAG: N B for V vertices, F faces, model NAME (G groups, flags)" */
br_size_t carma_scratch_max;
int carma_scratch_max_vertices, carma_scratch_max_faces;
const void* carma_scratch_max_model;

static br_uint_32 BR_CALLBACK scratch_model_cb(br_model* model, void* arg) {
    if (model->prepared == carma_scratch_max_model) {
        const struct v11model* m = model->prepared;
        int g, vmax = 0;
        for (g = 0; g < m->ngroups; g++) {
            if (carma_group(m, g)->nvertices > vmax) {
                vmax = carma_group(m, g)->nvertices;
            }
        }
        printf(" model %s (%d groups, the biggest %d vertices, %d vertices in all)",
            model->identifier ? model->identifier : "?", m->ngroups, vmax, model->nvertices);
        *(int*)arg = 1;
    }
    return 0;
}

static void scratch_report(const char* tag) {
    int found = 0;
    printf("scratch %s: %u B for %d vertices, %d faces;", tag, (unsigned)carma_scratch_max,
        carma_scratch_max_vertices, carma_scratch_max_faces);
    BrModelEnum(NULL, scratch_model_cb, &found);
    printf("%s\n", found ? "" : " model not registered");
    carma_scratch_max = 0;
}
#endif

void carma_probe_models(const char* tag) {
    model_sum_t t = { 0 };
#ifdef CARMA_SCRATCH_STATS
    scratch_report(tag);
#endif
#ifdef CARMA_EMU
    uint32_t ro, temp;
    carma_alloc_arenas(&ro, &temp);
    if (temp != 0) {
        /* placed by a profile: BRender's registry is in the emulator-only arena
         * (tools/emu/snapshot_check.sh), which a restored snapshot cannot read, as the printer */
        printf("models %s: not counted (the registry is out of the image)\n", tag);
        return;
    }
#endif
    BrModelEnum(NULL, sum_model, &t);
    printf("models %s: %u prepared models, %u groups, %u faces, %u vertices, %u edges, %u bytes\n", tag,
        t.models, t.groups, t.faces, t.vertices, t.edges, t.bytes);
}

/* --materials: every material of the loaded race, what decides how it is drawn. What a race can draw
 * must have its code in the printer's image, seen in a test drive or not. */
int carma_materials;

static br_uint_32 BR_CALLBACK material_cb(br_material* m, void* arg) {
    const br_pixelmap* t = m->colour_map;
    (void)arg;
    printf("material %s: flags 0x%x, texture %dx%d row %d type %d, shade %d blend %d fog %d, index %d+%d, light %.3g %.3g %.3g, "
           "matrix %.3g %.3g %.3g %.3g\n",
        m->identifier != NULL ? m->identifier : "?", (unsigned)m->flags, t != NULL ? t->width : 0, t != NULL ? t->height : 0,
        t != NULL ? t->row_bytes : 0, t != NULL ? t->type : -1, m->index_shade != NULL, m->index_blend != NULL,
        m->index_fog != NULL, m->index_base, m->index_range, (double)m->ka, (double)m->kd, (double)m->ks, (double)m->map_transform.m[0][0],
        (double)m->map_transform.m[0][1], (double)m->map_transform.m[1][0], (double)m->map_transform.m[1][1]);
    return 0;
}

/* --draw-materials: draws them too, each for two frames in front of the camera: across the picture's
 * edges and small in its middle. No drive sees every wall of the town from everywhere; this way the code
 * each kind of material needs (rasterisers, lighting, culling, called through pointers) is found all the
 * same, for the list of functions of the printer's image (tools/emu/snapshot_check.sh). */
int carma_draw_materials;
extern br_pixelmap* gOil_pixies[1]; /* oil.c */
static br_material* drawn[1024];
static int drawn_count, drawn_frame;
static br_actor* sheet[2];

static br_uint_32 BR_CALLBACK collect_cb(br_material* m, void* arg) {
    (void)arg;
    if (drawn_count < (int)BR_ASIZE(drawn)) {
        drawn[drawn_count++] = m;
    }
    return 0;
}

static br_actor* new_sheet(float half) {
    static const unsigned char corners[4][3] = { { 0, 1, 2 }, { 0, 2, 3 }, { 2, 1, 0 }, { 3, 2, 0 } };
    br_actor* a = BrActorAllocate(BR_ACTOR_MODEL, NULL);
    br_model* m = BrModelAllocate("a sheet of a material", 4, 4);
    int i, k;
    for (i = 0; i < 4; i++) {
        const float u = i == 1 || i == 2 ? 1.f : 0.f, v = i >= 2 ? 1.f : 0.f;
        BrVector3Set(&m->vertices[i].p, (2.f * u - 1.f) * half, (2.f * v - 1.f) * half, 0.f);
        BrVector2Set(&m->vertices[i].map, 2.f * u, 2.f * (1.f - v));
        m->vertices[i].index = (br_uint_8)(16 * i); /* light, for the prelit */
        for (k = 0; k < 3; k++) {
            m->faces[i].vertices[k] = corners[i][k]; /* both sides */
        }
        m->faces[i].smoothing = i < 2 ? 1 : 2;
    }
    BrModelAdd(m);
    a->model = m;
    a->render_style = BR_RSTYLE_NONE;
    BrActorAdd(gNon_track_actor, a);
    return a;
}

void carma_probe_materials(void) {
    if (carma_materials) {
        extern br_actor* gLight_array[]; /* graphics.c, these two */
        extern int gNumber_of_lights;
        int i;
        for (i = 0; i < gNumber_of_lights; i++) {
            const br_light* l = gLight_array[i]->type_data;
            printf("lamp %d: type %d (0 point, 1 direct, 2 spot)\n", i, l->type);
        }
        BrMaterialEnum(NULL, material_cb, NULL);
    }
    if (carma_draw_materials) {
        drawn_count = drawn_frame = 0;
        BrMaterialEnum(NULL, collect_cb, NULL);
        sheet[0] = new_sheet(3.f);
        sheet[1] = new_sheet(0.05f);
        printf("materials: %d to draw\n", drawn_count);
    }
}

static void draw_materials_frame(void) {
    br_actor* a;
    if (sheet[0] == NULL) {
        return;
    }
    sheet[0]->render_style = sheet[1]->render_style = BR_RSTYLE_NONE;
    if (drawn_frame >= 2 * drawn_count) {
        if (drawn_frame++ == 2 * drawn_count) {
            printf("materials: all %d drawn\n", drawn_count);
        }
        return;
    }
    a = sheet[drawn_frame & 1];
    a->material = drawn[drawn_frame++ >> 1];
    if ((drawn_frame & 1) != 0) {
        br_material* m = a->material;
        if (carma_materials) {
            printf("drawing material %d %s\n", drawn_frame >> 1, m->identifier != NULL ? m->identifier : "?");
            fflush(stdout);
        }
        if (m->colour_map == NULL && m->index_range == 0) {
            m->colour_map = gOil_pixies[0]; /* oil: gets its texture when it is spilt */
        }
        BrMaterialUpdate(m, BR_MATU_ALL); /* some are doubles which nothing uses, their old texture freed */
    }
    a->render_style = BR_RSTYLE_DEFAULT;
    BrMatrix34Copy(&a->t.t.mat, &gCamera_to_world); /* facing the camera, half a unit before it */
    a->t.type = BR_TRANSFORM_MATRIX34;
    BrVector3Set((br_vector3*)a->t.t.mat.m[3], gCamera_to_world.m[3][0] - 0.5f * gCamera_to_world.m[2][0],
        gCamera_to_world.m[3][1] - 0.5f * gCamera_to_world.m[2][1], gCamera_to_world.m[3][2] - 0.5f * gCamera_to_world.m[2][2]);
}

#ifdef CARMA_WRITE_TRACK
/* ---- the snapshot builder's rules by kind (HANDOFF.md, phase C) -----------------------------
 * At the script's freeze step: every block that belongs to something the race moves or swaps
 * goes to RAM, whether this run wrote it or not: pedestrians, skid marks, gibs, non-car objects
 * (and their neighbours in the actor lists: taking one out writes their links), the car shadow,
 * the cars, the non-car objects still in the track. For an actor: its block, its neighbours, its
 * model and material with their resource
 * trees (prepared data, vertices, faces), the material's stored renderer state and its tree
 * (the primitive state), and its children; for the cars the actors only. */

extern br_model* gShadow_model;               /* graphics.c */
extern tShrapnel gShrapnel[CARMA_SHRAPNEL];   /* spark.c */
extern tSplash gSplash[CARMA_SPLASHES];       /* spark.c */
extern tOil_spill_info gOily_spills[CARMA_OIL_SPILLS]; /* oil.c */
extern br_material* gShadow_material;         /* graphics.c */

static br_uint_32 BR_CALLBACK mark_tree(void* res, void* arg) {
    (void)arg;
    carma_mark_ram(res);
    BrResChildEnum(res, mark_tree, NULL);
    return 0;
}

static void mark_res(void* res) {
    if (res != NULL) {
        mark_tree(res, NULL);
    }
}

static void mark_material(br_material* m) {
    if (m == NULL) {
        return;
    }
    mark_res(m);
    mark_res(m->stored);
}

static void mark_model(br_model* m, int faces) {
    int f;
    if (m == NULL) {
        return;
    }
    mark_res(m);
    mark_res(m->prepared);
    mark_res(m->stored);
    if (faces && m->faces != NULL) {
        for (f = 0; f < m->nfaces; f++) {
            if (m->faces[f].material != NULL && m->faces[f].material != m->faces[f > 0 ? f - 1 : 0].material) {
                mark_material(m->faces[f].material);
            }
        }
        if (m->nfaces > 0) {
            mark_material(m->faces[0].material);
        }
    }
}

/* models: 0 for actors that only move (their transforms and links): the cars, rigid in the low
 * memory mode (a deformable car's models are written, and the write profile catches them) */
static void mark_actor(br_actor* a, int depth, int models) {
    br_actor* c;
    if (a == NULL || depth > 8) {
        return;
    }
    mark_res(a);
    carma_mark_ram(a->prev); /* the previous sibling's next field, or the parent's children */
    carma_mark_ram(a->next);
    carma_mark_ram(a->parent);
    if (models) {
        mark_model(a->model, 1);
        mark_material(a->material);
    }
    for (c = a->children; c != NULL; c = c->next) {
        mark_actor(c, depth + 1, models);
    }
}

/* Non-car objects still in the track (an identifier "&NN..."): on a hit DoPullActorFromWorld
 * (car.c) rewrites the identifier, takes the actor out of its list and hangs it elsewhere. */
static void mark_track_non_cars(br_actor* a, int depth) {
    br_actor* c;
    if (a == NULL || depth > 16) {
        return;
    }
    if (a->identifier != NULL && a->identifier[0] == '&') {
        mark_actor(a, 0, 0);
        carma_mark_ram(a->identifier);
    }
    for (c = a->children; c != NULL; c = c->next) {
        mark_track_non_cars(c, depth + 1);
    }
}

extern br_pixelmap* gTemp_screen; /* pc-all/allsys.c: the low resolution menus' screen */
extern br_pixelmap* gCurrent_splash; /* graphics.c */

/* Identifiers a race reads, kept in flash while the other strings leave the image: materials'
 * (car.c the surface under a wheel by the name's first character, raycast.c and finteray.c skip
 * "!" ones) and actors' (finteray.c, car.c: "&" non-car objects and their numbers) */
static void keep_material_name(br_material* m) {
    if (m != NULL) {
        carma_mark_keep(m->identifier);
    }
}

static br_uint_32 BR_CALLBACK keep_material_cb(br_material* m, void* arg) {
    (void)arg;
    keep_material_name(m);
    return 0;
}

#ifdef CARMA_PIX_STATS
/* a measuring aid: "pix SEQ CLASS W H NAME" for the pixels of each registered pixelmap */
static br_uint_32 BR_CALLBACK pix_cb(br_pixelmap* pm, void* arg) {
    if (pm != NULL && pm->pixels != NULL) {
        printf("pix %u %s %u %u %s\n", carma_mem_seq(pm->pixels), (const char*)arg, pm->width, pm->height,
            pm->identifier != NULL ? pm->identifier : "?");
    }
    return 0;
}
#endif

static void keep_actor_names(br_actor* a, int depth) {
    br_actor* c;
    if (a == NULL || depth > 32) {
        return;
    }
    carma_mark_keep(a->identifier);
    keep_material_name(a->material);
    if (a->model != NULL && a->model->prepared != NULL) {
        const struct v11model* m = a->model->prepared;
        int g;
        for (g = 0; g < m->ngroups; g++) {
            keep_material_name(carma_group(m, g)->user); /* Dethrace's face material (world.c) */
        }
    }
    for (c = a->children; c != NULL; c = c->next) {
        keep_actor_names(c, depth + 1);
    }
}

void carma_snapshot_rules(void) {
    int i;
    /* the PC's screens a race leaves alone: the virtual frame buffer's front pixels (the
     * harness presents the back screen) and the menus' low resolution screen; the printer has
     * its own display buffers */
    carma_mark_temp(gScreen->pixels);
    if (gTemp_screen != NULL) {
        carma_mark_temp(gTemp_screen->pixels);
    }
    /* full-screen pictures a race does not show on the printer: the loading screen, still held
     * as the splash (KillSplashScreen frees it after the race), and the track map of the map
     * view (gMap_mode, a key the printer has not) */
    if (gCurrent_splash != NULL) {
        carma_mark_temp(gCurrent_splash->pixels);
    }
    if (gCurrent_race.map_image != NULL) {
        carma_mark_temp(gCurrent_race.map_image->pixels);
    }
#if CARMA_PRINTER
    /* the race draws only its 3D window (port/printer_view.c): the 320x200 back screen and depth
     * buffer the menus used, the headups' pictures and fonts and the power-ups' icons are not
     * touched by it */
    {
        extern br_pixelmap* gHeadup_images[32];
        extern void* carma_old_back_pixels, * carma_old_depth_pixels; /* printer_view.c */
        carma_mark_temp(carma_old_back_pixels);
        carma_mark_temp(carma_old_depth_pixels);
        for (i = 0; i < 32; i++) {
            if (gHeadup_images[i] != NULL) {
                carma_mark_temp(gHeadup_images[i]->pixels);
                carma_mark_temp(gHeadup_images[i]);
            }
        }
        for (i = 0; i < (int)COUNT_OF(gFonts); i++) {
            if (gFonts[i].images != NULL) {
                carma_mark_temp(gFonts[i].images->pixels);
                carma_mark_temp(gFonts[i].images);
            }
        }
        for (i = 0; i < (int)COUNT_OF(gFizzle_in); i++) {
            if (gFizzle_in[i] != NULL) {
                carma_mark_temp(gFizzle_in[i]->pixels);
            }
        }
        for (i = 0; i < gNumber_of_powerups; i++) {
            if (gPowerup_array[i].icon != NULL) {
                carma_mark_temp(gPowerup_array[i].icon->pixels);
            }
        }
    }
#endif
    BrMaterialEnum(NULL, keep_material_cb, NULL);
    keep_actor_names(gUniverse_actor, 0);
#ifdef CARMA_PIX_STATS
    BrMapEnum(NULL, pix_cb, "map");
    BrTableEnum(NULL, pix_cb, "table");
#endif
#if !CARMA_STATIC_NON_CARS
    mark_track_non_cars(gProgram_state.track_spec.the_actor, 0);
#endif
    for (i = 0; i < gPed_count; i++) {
        mark_actor(gPedestrian_array[i].actor, 0, 1);
    }
    carma_mark_ram(gPedestrian_array);
    for (i = 0; i < (int)(sizeof(gSkids) / sizeof(gSkids[0])); i++) {
        mark_actor(gSkids[i].actor, 0, 0);
    }
    mark_res(gSkids[0].actor->model->prepared); /* the marks' one model: skidmark.c DrawSkid */
    carma_mark_ram(gPowerup_live);
    for (i = 0; i < (int)(sizeof(gPed_gibs) / sizeof(gPed_gibs[0])); i++) {
        mark_actor(gPed_gibs[i].actor, 0, !CARMA_ONE_GIB_MODEL);
    }
#if !CARMA_STATIC_NON_CARS /* else nothing knocks them loose: their specs stay as loaded */
    for (i = 0; i < gProgram_state.num_non_car_spaces; i++) {
        mark_actor(gProgram_state.non_cars[i].collision_info.car_master_actor, 0, 1);
    }
    carma_mark_ram(gProgram_state.non_cars);
#endif
    /* shrapnel (spark.c: 15 actors hung under gNon_track_actor when a crash throws debris, moved
     * every frame, taken off again) and oil spills (oil.c: actors there from the start): with the list they sit in, whose links change as they come and
     * go. Found by make snapshot-check when a drive on the M4 threw debris the PC's had not. */
    for (i = 0; i < (int)(sizeof(gShrapnel) / sizeof(gShrapnel[0])); i++) {
        mark_actor(gShrapnel[i].actor, 0, 0);
    }
    for (i = 0; i < (int)(sizeof(gOily_spills) / sizeof(gOily_spills[0])); i++) {
        mark_actor(gOily_spills[i].actor, 0, 0);
        mark_material(gOily_spills[i].actor->material); /* its texture changes */
    }
    /* splashes (spark.c: hung in and out of the scene every frame a car is in water). A random drive found
     * them in flash (tools/emu/more_drives.py): the lists they are put in would have ended there. */
    for (i = 0; i < (int)(sizeof(gSplash) / sizeof(gSplash[0])); i++) {
        mark_actor(gSplash[i].actor, 0, 0);
    }
    if (gNon_track_actor != NULL) {
        br_actor* c;
        carma_mark_ram(gNon_track_actor);
        for (c = gNon_track_actor->children; c != NULL; c = c->next) {
            carma_mark_ram(c);
        }
    }
    mark_model(gShadow_model, 0); /* its faces and vertices point at ProcessShadow's stack */
    mark_material(gShadow_material);
    mark_actor(gProgram_state.current_car.car_master_actor, 0, 0);
    for (i = 0; i < gCurrent_race.number_of_racers; i++) {
        if (gCurrent_race.opponent_list[i].car_spec != NULL) {
            mark_actor(gCurrent_race.opponent_list[i].car_spec->car_master_actor, 0, 0);
            carma_mark_ram(gCurrent_race.opponent_list[i].car_spec);
        }
    }
}
#endif

#ifdef CARMA_BUILDER_PLAT
/* Where the game's records keep what tools/printer/boot_test.py changes and reads (--water, --chase): it takes the
 * numbers from the ELF (kept there by tools/printer/printer.ld), in its order. Not in the image. */
const uint32_t carma_test_layout[] = {
    0x3159414C, /* "LAY1" */
    offsetof(tProgram_state, current_car),
    offsetof(tProgram_state, AI_vehicles.opponents),
    offsetof(tOpponent_spec, car_spec),
    offsetof(tOpponent_spec, player_to_oppo_d),
    offsetof(tOpponent_spec, next_sections) + sizeof(((tOpponent_spec*)0)->next_sections), /* its flags */
    offsetof(tCar_spec, car_master_actor),
    offsetof(tCar_spec, old_frame_mat),
    offsetof(tCar_spec, oldmat),
    offsetof(tCar_spec, box_face_ref),
    offsetof(tCar_spec, v),
    offsetof(tCar_spec, omega),
    offsetof(br_actor, t.t.mat),
};
#endif
