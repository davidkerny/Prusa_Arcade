/* The render demo's scene (port/demo_scene.c), shared by the printer and the PC. */
#ifndef DEMO_SCENE_H
#define DEMO_SCENE_H

#include <stdint.h>

#include "brender.h"

#define DEMO_SCENES 7

/* Builds the scene; BrBegin() first, buffers: BR_PMT_INDEX_8 and BR_PMT_DEPTH_16 pixelmaps. */
int demo_init(br_pixelmap* colour, br_pixelmap* depth);
/* Draws one frame of scene 0..DEMO_SCENES-1, the cube turned by angle_deg10 / 10 degrees. */
void demo_frame(int scene, unsigned angle_deg10);
const char* demo_scene_name(int scene);
/* 256 x R,G,B (0-255). */
const uint8_t* demo_palette(void);

#endif
