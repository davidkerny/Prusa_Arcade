/*
 * Synthetic BRender scenes without game data: the renderer path the game uses
 * (virtual frame buffer, softrend, pentprim, 8-bit, 16-bit z-buffer) on a cube and a ground
 * grid with procedural textures, a procedural palette and shade table, one direct light.
 *
 *   render_test OUTDIR [frames] [mem]
 *
 * Prints one line per scene and frame: "frame SCENE N crc32" of the 8-bit colour buffer,
 * the host time per frame, and which pentprim rasterisers matched (PRUSA_CARMA_PRIM_STATS).
 * Saves OUTDIR/SCENE-N.ppm for the first and last frame. tools/render_test/golden.txt holds
 * the CRCs of the reference renderer: a rasteriser rewrite (HANDOFF.md, phase E) must keep
 * them or explain each change. "mem": colour and depth buffers are plain memory pixelmaps
 * (BrPixelmapAllocate on our own arrays, as the printer places them in CCM and SRAM) instead
 * of pixelmaps matched from the virtual frame buffer device; the CRCs must not change.
 */
#include "brender.h"

#include "carma_port.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "br_mem_names.h"

void BR_CALLBACK _BrBeginHook(void) {
    struct br_device* BR_EXPORT BrDrv1SoftPrimBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1SoftRendBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1VirtualFramebufferBegin(char* arguments);

    BrDevAddStatic(NULL, BrDrv1SoftPrimBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1SoftRendBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1VirtualFramebufferBegin, NULL);
}

void BR_CALLBACK _BrEndHook(void) {
}

extern void carma_prim_stats_print(void);
extern void carma_prim_stats_reset(void);

/* tools/render_test/m4_linux.c (the M4 build under qemu-arm) prints its counters here. */
__attribute__((weak)) void carma_scene_report(const char* name, int frames) {
    (void)name;
    (void)frames;
}

/* Called before (1) and after (0) each frame's render: tools/render_test/m4_count.py counts the
 * M4 build's instructions between the calls (qemu-arm's execution log). */
__attribute__((weak, noinline)) void carma_frame_mark(int on) {
    __asm__ volatile("" : : "r"(on) : "memory");
}

/* RT_W/RT_H: another frame size, e.g. the printer demo's 256x128 for m4-count calibration */
#ifdef RT_W
#define W RT_W
#define H RT_H
#else
#define W 320
#define H 200
#endif
#define SHADES 32

static br_pixelmap *screen, *colour, *depth, *palette, *shade;
static br_colour pal_rgb[256];
static br_actor *world, *camera, *light, *cube, *ground;

static void BR_CALLBACK pal_changed(br_colour entries[256]) {
    memcpy(pal_rgb, entries, sizeof(pal_rgb));
}

static void BR_CALLBACK swap(br_pixelmap* back) {
    (void)back;
}

static uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    size_t i;
    int k;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

/* 8 hue groups x 32 brightness steps: index = group * 32 + level. */
static void make_palette(void) {
    static const int hue[8][3] = { { 255, 255, 255 }, { 255, 60, 40 }, { 60, 220, 60 }, { 60, 90, 255 },
        { 255, 220, 40 }, { 40, 220, 220 }, { 220, 60, 220 }, { 200, 140, 80 } };
    int g, l;
    palette = BrPixelmapAllocate(BR_PMT_RGBX_888, 1, 256, NULL, 0);
    for (g = 0; g < 8; g++) {
        for (l = 0; l < 32; l++) {
            br_uint_32* px = (br_uint_32*)((char*)palette->pixels + (g * 32 + l) * palette->row_bytes);
            *px = BR_COLOUR_RGB(hue[g][0] * l / 31, hue[g][1] * l / 31, hue[g][2] * l / 31);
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
            int g = c / 32, l = c % 32;
            row[c] = (br_uint_8)(g * 32 + l * s / (SHADES - 1));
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
                int sq = ((x * 8 / size) + (y * 8 / size)) & 1;
                v = sq ? 1 * 32 + 28 : 4 * 32 + 20;
            } else { /* road: grey with a dashed centre line and kerbs */
                v = 0 * 32 + 12 + ((x * 7 + y * 13) & 3);
                if (x < size / 16 || x >= size - size / 16) {
                    v = (y / (size / 8)) & 1 ? 1 * 32 + 30 : 0 * 32 + 31;
                } else if (abs(x - size / 2) < size / 32 && (y / (size / 4)) % 2 == 0) {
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

/* Blend table: row = the colour under, column = the texel; the result keeps the texel's hue
 * group at the mean brightness of both. */
static br_pixelmap* blend;
static void make_blend_table(void) {
    int a, b;
    blend = BrPixelmapAllocate(BR_PMT_INDEX_8, 256, 256, NULL, 0);
    for (a = 0; a < 256; a++) {
        br_uint_8* row = (br_uint_8*)blend->pixels + a * blend->row_bytes;
        for (b = 0; b < 256; b++) {
            row[b] = (br_uint_8)((b / 32) * 32 + ((a % 32) + (b % 32)) / 2);
        }
    }
    blend->identifier = "blend";
    BrTableAdd(blend);
}

static br_material* make_material(const char* name, br_pixelmap* map, br_uint_32 flags, br_colour col, int opacity) {
    br_material* m = BrMaterialAllocate((char*)name);
    m->colour_map = map;
    if (opacity < 255) { /* blended (ZTB rasterisers) through the blend table */
        m->opacity = (br_uint_8)opacity;
        m->index_blend = blend;
    }
    /* lit materials shade through the table; unlit textures draw the texels as they are */
    m->index_shade = (flags & BR_MATF_LIGHT) ? shade : NULL;
    m->flags = flags;
    m->colour = col;
    m->ka = BR_UFRACTION(0.25);
    m->kd = BR_UFRACTION(0.75);
    m->ks = BR_UFRACTION(0.0);
    m->index_base = 2 * 32;
    m->index_range = 31;
    BrMaterialAdd(m);
    return m;
}

static br_model* make_cube(br_material* mat) {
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
        m->faces[f * 2].material = m->faces[f * 2 + 1].material = mat;
        m->faces[f * 2].smoothing = m->faces[f * 2 + 1].smoothing = 1;
    }
    BrModelAdd(m);
    return m;
}

/* A road-like grid: N x N quads, 1 texture repeat per quad (2 triangles each). */
static br_model* make_ground(br_material* mat, int n) {
    br_model* m = BrModelAllocate("ground", (n + 1) * (n + 1), n * n * 2);
    int x, z, f = 0;
    for (z = 0; z <= n; z++) {
        for (x = 0; x <= n; x++) {
            br_vertex* v = &m->vertices[z * (n + 1) + x];
            BrVector3Set(&v->p, BR_SCALAR((x - n / 2) * 20), BR_SCALAR(-12), BR_SCALAR((z - n) * 20));
            BrVector2Set(&v->map, BR_SCALAR(x), BR_SCALAR(z));
        }
    }
    for (z = 0; z < n; z++) {
        for (x = 0; x < n; x++) {
            int a = z * (n + 1) + x, b = a + 1, c = a + n + 2, d = a + n + 1;
            m->faces[f].vertices[0] = a;
            m->faces[f].vertices[1] = d;
            m->faces[f].vertices[2] = c;
            m->faces[f].material = mat;
            f++;
            m->faces[f].vertices[0] = a;
            m->faces[f].vertices[1] = c;
            m->faces[f].vertices[2] = b;
            m->faces[f].material = mat;
            f++;
        }
    }
    BrModelAdd(m);
    return m;
}

static void save_ppm(const char* dir, const char* name, int n) {
    char path[512];
    FILE* f;
    int x, y;
    if (strcmp(dir, "-") == 0) {
        return; /* no shots (the M4 build under qemu has no files) */
    }
    snprintf(path, sizeof(path), "%s/%s-%03d.ppm", dir, name, n);
    f = fopen(path, "wb");
    if (f == NULL) {
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", colour->width, colour->height);
    for (y = 0; y < colour->height; y++) {
        const br_uint_8* row = (const br_uint_8*)colour->pixels + y * colour->row_bytes;
        for (x = 0; x < colour->width; x++) {
            br_colour c = pal_rgb[row[x]];
            unsigned char rgb[3] = { (unsigned char)BR_RED(c), (unsigned char)BR_GRN(c), (unsigned char)BR_BLU(c) };
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

#if defined(__SANITIZE_ADDRESS__)
#define TIME_NOTE " (ASan)"
#else
#define TIME_NOTE ""
#endif

typedef struct {
    const char* name;
    br_uint_32 flags;
    int texture;   /* 0 none, 1 checker 64, 2 road 256, 3 checker 48 (not a power of 2) */
    int opacity;   /* 255 opaque; less: blended through the blend table */
} scene_t;

/* Only rasterisers the BRender fork ported from assembly work (the others are BrAbort()
 * stubs): the ones Carmageddon uses. These scenes pick some of them (see the "prim" lines). */
static const scene_t scenes[] = {
    { "flat_lit", BR_MATF_LIGHT, 0, 255 },
    { "smooth_lit", BR_MATF_LIGHT | BR_MATF_SMOOTH, 0, 255 },
    { "tex_unlit", BR_MATF_SMOOTH, 1, 255 },
    { "tex_lit", BR_MATF_LIGHT | BR_MATF_SMOOTH, 1, 255 },
    { "tex_npow2_lit", BR_MATF_LIGHT | BR_MATF_SMOOTH, 3, 255 },
    { "tex_persp", BR_MATF_PERSPECTIVE | BR_MATF_SMOOTH, 2, 255 },
    { "tex_persp_lit", BR_MATF_PERSPECTIVE | BR_MATF_LIGHT | BR_MATF_SMOOTH, 2, 255 },
    { "tex_blend", BR_MATF_SMOOTH, 1, 128 },
    { "tex_npow2", BR_MATF_SMOOTH, 3, 255 },
    { "tex_npow2_blend", BR_MATF_SMOOTH, 3, 128 },
};

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    int frames = argc > 2 ? atoi(argv[2]) : 8;
    static br_device_virtualfb_callback_procs cb;
    br_pixelmap *checker, *road, *odd;
    unsigned s;

    if (BrBegin() != BRE_OK) {
        printf("BrBegin failed\n");
        return 1;
    }
    cb.palette_changed = pal_changed;
    cb.swap_buffers = swap;
    if (argc > 3 && strcmp(argv[3], "nodev") == 0) {
        /* no output device at all (the printer converts the palette itself) */
        static br_uint_8 colour_pixels[W * H];
        static br_uint_16 depth_pixels[W * H];
        colour = BrPixelmapAllocate(BR_PMT_INDEX_8, W, H, colour_pixels, BR_PMAF_NORMAL);
        depth = BrPixelmapAllocate(BR_PMT_DEPTH_16, W, H, depth_pixels, BR_PMAF_NORMAL);
    } else if ((BrDevBeginVar(&screen, "virtualframebuffer", BRT_WIDTH_I32, W, BRT_HEIGHT_I32, H,
                    BRT_VIRTUALFB_CALLBACKS_P, &cb, BR_NULL_TOKEN), screen == NULL)) {
        printf("no screen\n");
        return 1;
    } else if (argc > 3 && strcmp(argv[3], "mem") == 0) {
        static br_uint_8 colour_pixels[W * H];
        static br_uint_16 depth_pixels[W * H];
        colour = BrPixelmapAllocate(BR_PMT_INDEX_8, W, H, colour_pixels, BR_PMAF_NORMAL);
        depth = BrPixelmapAllocate(BR_PMT_DEPTH_16, W, H, depth_pixels, BR_PMAF_NORMAL);
    } else {
        colour = BrPixelmapMatch(screen, BR_PMMATCH_OFFSCREEN);
        depth = BrPixelmapMatch(colour, BR_PMMATCH_DEPTH_16);
    }
    colour->origin_x = depth->origin_x = W / 2;
    colour->origin_y = depth->origin_y = H / 2;
    BrZbBegin(colour->type, depth->type);

    make_palette();
    if (screen != NULL) {
        BrDevPaletteSetOld(palette);
    } else {
        int i;
        for (i = 0; i < 256; i++) {
            pal_rgb[i] = *(br_uint_32*)((char*)palette->pixels + i * palette->row_bytes);
        }
    }
    make_shade_table();
    make_blend_table();
    checker = make_texture("checker", 64, 0);
    road = make_texture("road", 256, 1);
    odd = make_texture("odd", 48, 0);

    world = BrActorAllocate(BR_ACTOR_NONE, NULL);
    camera = BrActorAdd(world, BrActorAllocate(BR_ACTOR_CAMERA, NULL));
    camera->t.type = BR_TRANSFORM_MATRIX34;
    BrMatrix34Translate(&camera->t.t.mat, BR_SCALAR(0), BR_SCALAR(4), BR_SCALAR(45));
    {
        br_camera* cd = (br_camera*)camera->type_data;
        cd->type = BR_CAMERA_PERSPECTIVE_FOV;
        cd->field_of_view = BrDegreeToAngle(60);
        cd->aspect = BR_DIV(BR_SCALAR(W), BR_SCALAR(H));
        cd->hither_z = BR_SCALAR(1);
        cd->yon_z = BR_SCALAR(400);
    }
    light = BrActorAdd(world, BrActorAllocate(BR_ACTOR_LIGHT, NULL));
    ((br_light*)light->type_data)->type = BR_LIGHT_DIRECT;
    BrMatrix34RotateX(&light->t.t.mat, BR_ANGLE_DEG(-45));
    BrLightEnable(light);

    for (s = 0; s < sizeof(scenes) / sizeof(scenes[0]); s++) {
        const scene_t* sc = &scenes[s];
        const char* only = getenv("RENDER_SCENE"); /* one scene only (profiling) */
        if (only != NULL && strcmp(only, sc->name) != 0) {
            continue;
        }
        br_pixelmap* map = sc->texture == 1 ? checker : sc->texture == 2 ? road : sc->texture == 3 ? odd : NULL;
        br_material* mat = make_material(sc->name, map, sc->flags, BR_COLOUR_RGB(60, 200, 60), sc->opacity);
        br_actor* model_actor;
        double total_ms = 0;
        int f;

        cube = BrActorAdd(world, BrActorAllocate(BR_ACTOR_MODEL, NULL));
        cube->model = make_cube(mat);
        ground = BrActorAdd(world, BrActorAllocate(BR_ACTOR_MODEL, NULL));
        ground->model = make_ground(mat, 12);
        model_actor = cube;
        carma_prim_stats_reset();
        for (f = 0; f < frames; f++) {
            clock_t t0;
            BrMatrix34RotateY(&model_actor->t.t.mat, BR_ANGLE_DEG(f * 360.0 / frames + 20));
            BrMatrix34PostRotateX(&model_actor->t.t.mat, BR_ANGLE_DEG(25));
            BrPixelmapFill(colour, 0);
            BrPixelmapFill(depth, 0xFFFFFFFF);
            t0 = clock();
            carma_frame_mark(1);
            BrZbSceneRender(world, camera, colour, depth);
            carma_frame_mark(0);
            total_ms += (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            printf("frame %s %d %08x\n", sc->name, f, crc32((const uint8_t*)colour->pixels, (size_t)colour->row_bytes * colour->height));
            if (f == 0 || f == frames - 1) {
                save_ppm(dir, sc->name, f);
            }
        }
        printf("time %s %.2f ms/frame%s\n", sc->name, total_ms / frames, TIME_NOTE);
        printf("heap %s in use %u B, peak %u B\n", sc->name, (unsigned)carma_mem_current(), (unsigned)carma_mem_peak());
        carma_scene_report(sc->name, frames);
        carma_prim_stats_print();
        BrActorRemove(cube);
        BrActorRemove(ground);
        BrActorFree(cube);
        BrActorFree(ground);
    }
    {
        extern int carma_state_stack_peak, carma_state_stack_overflows, carma_lights_peak;
        printf("renderer state stack peak %d, overflows %d; lights peak %d\n", carma_state_stack_peak,
            carma_state_stack_overflows, carma_lights_peak);
    }
#if defined(PRUSA_CARMA) && !defined(CARMA_X87_DOUBLE)
    {
        extern unsigned x87_tag_misuse; /* engine/brender/x86emu: must stay 0 */
        printf("x87 tagged-register misuse %u\n", x87_tag_misuse);
    }
#endif
    carma_mem_report("render");
    BrEnd();
    return 0;
}
