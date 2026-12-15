/*
 * The render demo's scene: the game's renderer path (BRender softrend + pentprim, 8-bit,
 * 16-bit z-buffer) on a spinning cube over a road-like grid, procedural palette, shade table
 * and textures, one direct light; no game data. The same code runs on the printer
 * (port/xb_demo.c, the -renderdemo firmware) and on the PC (tools/render_test/demo_host.c).
 *
 * Memory as on the printer: the colour and depth buffers are the caller's (plain memory
 * pixelmaps, no output device: BRender draws the same, tools/render_test "nodev"); one cube
 * and one ground model shared by every scene, the scene's material set on the actors
 * (faces have none), so nothing is prepared again when the scene changes.
 */
#include "demo_scene.h"

#include <string.h>

#define SHADES 32
#define GROUND_N 8

static br_pixelmap *colour, *depth, *shade;
static br_actor *world, *camera, *light, *cube, *ground;
static br_material* materials[DEMO_SCENES];
static uint8_t palette_rgb[256][3];

static const char* const scene_names[DEMO_SCENES] = {
    "flat lit", "smooth lit", "texture", "texture lit", "texture lit 48x48", "perspective", "perspective lit",
};

static const struct {
    br_uint_32 flags;
    int texture; /* 0 none, 1 checker 64x64, 2 road 64x64, 3 checker 48x48 (not a power of 2) */
} scene_def[DEMO_SCENES] = {
    { BR_MATF_LIGHT, 0 },
    { BR_MATF_LIGHT | BR_MATF_SMOOTH, 0 },
    { BR_MATF_SMOOTH, 1 },
    { BR_MATF_LIGHT | BR_MATF_SMOOTH, 1 },
    { BR_MATF_LIGHT | BR_MATF_SMOOTH, 3 },
    { BR_MATF_PERSPECTIVE | BR_MATF_SMOOTH, 2 },
    { BR_MATF_PERSPECTIVE | BR_MATF_LIGHT | BR_MATF_SMOOTH, 2 },
};

const char* demo_scene_name(int scene) {
    return scene_names[scene];
}

const uint8_t* demo_palette(void) {
    return &palette_rgb[0][0];
}

/* 8 hue groups x 32 brightness steps: index = group * 32 + level. */
static void make_palette(void) {
    static const int hue[8][3] = { { 255, 255, 255 }, { 255, 60, 40 }, { 60, 220, 60 }, { 60, 90, 255 },
        { 255, 220, 40 }, { 40, 220, 220 }, { 220, 60, 220 }, { 200, 140, 80 } };
    int g, l;
    for (g = 0; g < 8; g++) {
        for (l = 0; l < 32; l++) {
            palette_rgb[g * 32 + l][0] = (uint8_t)(hue[g][0] * l / 31);
            palette_rgb[g * 32 + l][1] = (uint8_t)(hue[g][1] * l / 31);
            palette_rgb[g * 32 + l][2] = (uint8_t)(hue[g][2] * l / 31);
        }
    }
}

/* Shade table: row = light level 0..SHADES-1, column = texel; darker rows map to lower levels. */
static void make_shade_table(void) {
    int s, c;
    shade = BrPixelmapAllocate(BR_PMT_INDEX_8, 256, SHADES, NULL, 0);
    for (s = 0; s < SHADES; s++) {
        br_uint_8* row = (br_uint_8*)shade->pixels + s * shade->row_bytes;
        for (c = 0; c < 256; c++) {
            row[c] = (br_uint_8)((c / 32) * 32 + (c % 32) * s / (SHADES - 1));
        }
    }
    shade->identifier = "shade";
    BrTableAdd(shade);
}

static br_pixelmap* make_texture(const char* name, int size, int kind) {
    br_pixelmap* pm = BrPixelmapAllocate(BR_PMT_INDEX_8, size, size, NULL, 0);
    int x, y;
    for (y = 0; y < size; y++) {
        br_uint_8* row = (br_uint_8*)pm->pixels + y * pm->row_bytes;
        for (x = 0; x < size; x++) {
            int v;
            if (kind == 0) { /* checker of two hues, 8 squares */
                v = ((x * 8 / size) + (y * 8 / size)) & 1 ? 1 * 32 + 28 : 4 * 32 + 20;
            } else { /* road: grey, kerbs, a dashed centre line */
                v = 0 * 32 + 12 + ((x * 7 + y * 13) & 3);
                if (x < size / 16 || x >= size - size / 16) {
                    v = (y / (size / 8)) & 1 ? 1 * 32 + 30 : 0 * 32 + 31;
                } else if ((x - size / 2 < size / 32 && size / 2 - x < size / 32) && (y / (size / 4)) % 2 == 0) {
                    v = 4 * 32 + 31;
                }
            }
            row[x] = (br_uint_8)v;
        }
    }
    pm->identifier = (char*)name;
    BrMapAdd(pm);
    return pm;
}

static br_model* make_cube(void) {
    static const float P[8][3] = { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 },
        { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } };
    static const int F[6][4] = { { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 },
        { 1, 2, 6, 5 }, { 0, 4, 7, 3 } };
    static const float UV[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    br_model* m = BrModelAllocate("cube", 24, 12);
    int f, k;
    for (f = 0; f < 6; f++) {
        for (k = 0; k < 4; k++) {
            br_vertex* v = &m->vertices[f * 4 + k];
            BrVector3Set(&v->p, BR_SCALAR(P[F[f][k]][0] * 10), BR_SCALAR(P[F[f][k]][1] * 10), BR_SCALAR(P[F[f][k]][2] * 10));
            BrVector2Set(&v->map, BR_SCALAR(UV[k][0]), BR_SCALAR(UV[k][1]));
        }
        m->faces[f * 2].vertices[0] = f * 4;
        m->faces[f * 2].vertices[1] = f * 4 + 1;
        m->faces[f * 2].vertices[2] = f * 4 + 2;
        m->faces[f * 2 + 1].vertices[0] = f * 4;
        m->faces[f * 2 + 1].vertices[1] = f * 4 + 2;
        m->faces[f * 2 + 1].vertices[2] = f * 4 + 3;
        m->faces[f * 2].smoothing = m->faces[f * 2 + 1].smoothing = 1;
    }
    BrModelAdd(m);
    return m;
}

static br_model* make_ground(int n) {
    br_model* m = BrModelAllocate("ground", (n + 1) * (n + 1), n * n * 2);
    int x, z, f = 0;
    for (z = 0; z <= n; z++) {
        for (x = 0; x <= n; x++) {
            br_vertex* v = &m->vertices[z * (n + 1) + x];
            BrVector3Set(&v->p, BR_SCALAR((x - n / 2) * 24), BR_SCALAR(-12), BR_SCALAR((z - n) * 24));
            BrVector2Set(&v->map, BR_SCALAR(x), BR_SCALAR(z));
        }
    }
    for (z = 0; z < n; z++) {
        for (x = 0; x < n; x++) {
            int a = z * (n + 1) + x, b = a + 1, c = a + n + 2, d = a + n + 1;
            m->faces[f].vertices[0] = a;
            m->faces[f].vertices[1] = d;
            m->faces[f].vertices[2] = c;
            f++;
            m->faces[f].vertices[0] = a;
            m->faces[f].vertices[1] = c;
            m->faces[f].vertices[2] = b;
            f++;
        }
    }
    BrModelAdd(m);
    return m;
}

int demo_init(br_pixelmap* colour_buffer, br_pixelmap* depth_buffer) {
    br_pixelmap* tex[4];
    br_camera* cd;
    int i;

    colour = colour_buffer;
    depth = depth_buffer;
    colour->origin_x = depth->origin_x = colour->width / 2;
    colour->origin_y = depth->origin_y = colour->height / 2;
    BrZbBegin(colour->type, depth->type);

    make_palette();
    make_shade_table();
    tex[0] = NULL;
    tex[1] = make_texture("checker", 64, 0);
    tex[2] = make_texture("road", 64, 1);
    tex[3] = make_texture("odd", 48, 0);
    for (i = 0; i < DEMO_SCENES; i++) {
        br_material* m = BrMaterialAllocate((char*)scene_names[i]);
        m->colour_map = tex[scene_def[i].texture];
        m->index_shade = (scene_def[i].flags & BR_MATF_LIGHT) ? shade : NULL;
        m->flags = scene_def[i].flags;
        m->colour = BR_COLOUR_RGB(60, 200, 60);
        m->ka = BR_UFRACTION(0.25);
        m->kd = BR_UFRACTION(0.75);
        m->ks = BR_UFRACTION(0.0);
        m->index_base = 2 * 32;
        m->index_range = 31;
        BrMaterialAdd(m);
        materials[i] = m;
    }

    world = BrActorAllocate(BR_ACTOR_NONE, NULL);
    camera = BrActorAdd(world, BrActorAllocate(BR_ACTOR_CAMERA, NULL));
    camera->t.type = BR_TRANSFORM_MATRIX34;
    BrMatrix34Translate(&camera->t.t.mat, BR_SCALAR(0), BR_SCALAR(4), BR_SCALAR(45));
    cd = (br_camera*)camera->type_data;
    cd->type = BR_CAMERA_PERSPECTIVE_FOV;
    cd->field_of_view = BrDegreeToAngle(60);
    cd->aspect = BR_DIV(BR_SCALAR(colour->width), BR_SCALAR(colour->height));
    cd->hither_z = BR_SCALAR(1);
    cd->yon_z = BR_SCALAR(400);

    light = BrActorAdd(world, BrActorAllocate(BR_ACTOR_LIGHT, NULL));
    ((br_light*)light->type_data)->type = BR_LIGHT_DIRECT;
    BrMatrix34RotateX(&light->t.t.mat, BR_ANGLE_DEG(-45));
    BrLightEnable(light);

    cube = BrActorAdd(world, BrActorAllocate(BR_ACTOR_MODEL, NULL));
    cube->model = make_cube();
    ground = BrActorAdd(world, BrActorAllocate(BR_ACTOR_MODEL, NULL));
    ground->model = make_ground(GROUND_N);
    return 0;
}

void demo_frame(int scene, unsigned angle_deg10) {
    cube->material = materials[scene];
    ground->material = materials[scene];
    BrMatrix34RotateY(&cube->t.t.mat, BR_ANGLE_DEG(BR_SCALAR(angle_deg10) / 10));
    BrMatrix34PostRotateX(&cube->t.t.mat, BR_ANGLE_DEG(25));
    BrPixelmapFill(colour, 0);
    BrPixelmapFill(depth, 0xFFFFFFFF);
    BrZbSceneRender(world, camera, colour, depth);
}
