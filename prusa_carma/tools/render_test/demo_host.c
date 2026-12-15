/*
 * The render demo (port/demo_scene.c) on the PC at the printer's resolution: heap use as
 * the printer will see it (carma_alloc, emulated heap limit), CRC per frame, shots.
 *
 *   demo_host OUTDIR [frames_per_scene] [heap_limit]
 */
#include "brender.h"

#include "carma_port.h"
#include "demo_scene.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "br_mem_names.h"

void BR_CALLBACK _BrBeginHook(void) {
    struct br_device* BR_EXPORT BrDrv1SoftPrimBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1SoftRendBegin(char* arguments);

    BrDevAddStatic(NULL, BrDrv1SoftPrimBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1SoftRendBegin, NULL);
}

void BR_CALLBACK _BrEndHook(void) {
}

static br_uint_8 colour_pixels[DEMO_W * DEMO_H];
static br_uint_16 depth_pixels[DEMO_W * DEMO_H];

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

static void save_ppm(const char* dir, int scene, int f) {
    char path[512];
    const uint8_t* pal = demo_palette();
    FILE* out;
    int i;
    snprintf(path, sizeof(path), "%s/demo%d-%03d.ppm", dir, scene, f);
    out = fopen(path, "wb");
    if (out == NULL) {
        return;
    }
    fprintf(out, "P6\n%d %d\n255\n", DEMO_W, DEMO_H);
    for (i = 0; i < DEMO_W * DEMO_H; i++) {
        fwrite(pal + 3 * colour_pixels[i], 1, 3, out);
    }
    fclose(out);
}

extern int carma_state_stack_peak, carma_lights_peak;

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    int frames = argc > 2 ? atoi(argv[2]) : 8;
    br_pixelmap *colour, *depth;
    int s, f;

    carma_heap_limit = argc > 3 ? (size_t)strtoul(argv[3], NULL, 0) : 0;
    if (BrBegin() != BRE_OK) {
        printf("BrBegin failed\n");
        return 1;
    }
    colour = BrPixelmapAllocate(BR_PMT_INDEX_8, DEMO_W, DEMO_H, colour_pixels, BR_PMAF_NORMAL);
    depth = BrPixelmapAllocate(BR_PMT_DEPTH_16, DEMO_W, DEMO_H, depth_pixels, BR_PMAF_NORMAL);
    demo_init(colour, depth);
    printf("heap after init: in use %u B, peak %u B\n", (unsigned)carma_mem_current(), (unsigned)carma_mem_peak());
    for (s = 0; s < DEMO_SCENES; s++) {
        for (f = 0; f < frames; f++) {
            demo_frame(s, (unsigned)(f * 3600 / frames + 200));
            printf("frame demo%d %d %08x\n", s, f, crc32(colour_pixels, sizeof(colour_pixels)));
            if (f == 0) {
                save_ppm(dir, s, f);
            }
        }
    }
    printf("heap: in use %u B, peak %u B, failures %u; state stack peak %d, lights %d\n",
        (unsigned)carma_mem_current(), (unsigned)carma_mem_peak(), carma_alloc_failures,
        carma_state_stack_peak, carma_lights_peak);
    carma_mem_report("demo");
    BrEnd();
    return carma_alloc_failures != 0;
}
