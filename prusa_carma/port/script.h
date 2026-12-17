/*
 * Test scripts for the PC test (and later the printer's self test): one line per step,
 *
 *   FRAME KEYS [shot NAME] [mem TAG] [reset] [quit] [attract] [freeze] [screen N]
 *
 * FRAME = presented frame number at which the step starts (ascending); KEYS = scan code names
 * from engine/dethrace/harness/dethrace_scancodes.h without SCANCODE_ (RETURN, UP, X, ...)
 * joined by '+', or '-' for none; they stay held until the next step. shot = save the
 * picture of that frame as NAME.ppm; mem = print the heap statistics tagged TAG; reset = start
 * the heap peak again from the current use; quit = end the test with exit code 0; attract =
 * pedestrians run towards the cars from then on (the game's own power-up effect, for tests
 * that must run some over: tools/host_test/peds.txt); freeze = with --write-track, make the
 * heap read-only and count what is written from then on (carma_mem_freeze(), carma_port.h);
 * screen N = the game's screen size step N (SetScreenSize: each step takes 32x20 pixels off the
 * 3D view of 320x200; 0 is full, 2 the low memory mode's start (256x160), 4 gives 192x120,
 * tools/host_test/view192.txt).
 * A line "args OPTION..." adds game options for the run (e.g. "args -lomem", the game's low
 * memory mode). '#' starts a comment.
 */
#ifndef CARMA_SCRIPT_H
#define CARMA_SCRIPT_H

#include <stdint.h>

#define SCRIPT_MAX_STEPS 512
#define SCRIPT_MAX_ARGS 8

typedef struct {
    unsigned frame;
    uint32_t keys[8]; /* 256 key bits, as tHarness_platform.GetKeyboardState */
    char shot[32];
    char mem[32];
    uint8_t reset;
    uint8_t quit;
    uint8_t attract;
    uint8_t freeze;
    uint8_t screen; /* step + 1, 0: none */
} script_step_t;

/* Returns the number of steps, -1 on an error (printed). */
int script_load(const char* path);
/* The step starting exactly at this frame, or NULL. */
const script_step_t* script_at(unsigned frame);
/* Keys held at this frame (the last step at or before it). */
const uint32_t* script_keys(unsigned frame);
unsigned script_last_frame(void);
/* The script's game options ("args" lines), at most max of them into out; returns how many. */
int script_args(char** out, int max);

#endif
