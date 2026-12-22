/*
 * The PC test: Dethrace on the headless platform (port/plat_host.c).
 *
 *   carmahost --dir GAME_DIR [--script FILE] [--shots DIR] [--frame-ms N]
 *             [--max-frames N] [--heap-limit BYTES] [--seed N] [--write-track]
 *             [--write-enforce PROFILE] [--write-statics] [--read-track] [--alloc-log]
 *             [--alloc-profile FILE (make emu only)] [--freeze-at-start] [--args FILE]
 *             [--monkey SEED [--race-frames N] [--endless] [--play WHAT]] [--massacre N]
 *             [--no-time-limit] [--materials] [--draw-materials] [game options...]
 *
 * GAME_DIR holds DATA/ (the Carmageddon demo, data/carmdemo.zip unpacked, or the full game).
 * Game options pass to Dethrace (e.g. -lomem, -yon 0.5); -nosound -noreplay -nocutscenes are
 * always set: the printer has no sound card, no RAM for the 15 MB action replay and no Smacker
 * player. --write-track: every block on pages of its own, for the script's "freeze" step
 * (port/mem_track.c); --write-enforce: the same with a profile of the blocks that may be
 * written (carma_port.h); --read-track: reads counted too. --monkey: once the script has the race
 * going, a random driver takes over (port/host_monkey.c, --play and --massacre too). --no-time-limit: as the
 * printer races (carma_port.h). --materials: the race's materials and lamps, printed; --draw-materials: each of
 * them drawn once (port/host_probe.c).
 */
#include "brender.h"
#include "harness/config.h"
#include "harness/hooks.h"

#include "carma_port.h"
#include "carma_tune.h"
#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int Harness_Init(int* argc, char* argv[]);
extern void Harness_Quit(void);
extern int original_main(int pArgc, char* pArgv[]);

extern const char* host_shot_dir;
extern unsigned host_max_frames;

/* Only the software renderer and the memory frame buffer: no OpenGL driver is linked. */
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

/* --args FILE: the arguments read from FILE (whitespace-separated) in its place. The emulator
 * (tools/emu/run.py) uses it: ARM semihosting hands over a command line of 255 bytes at most. */
static int expand_args(int argc, char* argv[], char*** out) {
    static char* list[64];
    static char buf[2048];
    int i, n = 0;

    for (i = 0; i < argc && n < 63; i++) {
        if (strcmp(argv[i], "--args") == 0 && i + 1 < argc) {
            FILE* f = fopen(argv[++i], "r");
            size_t len;
            char* p;
            if (f == NULL) {
                printf("--args: cannot open %s\n", argv[i]);
                exit(2);
            }
            len = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[len] = '\0';
            for (p = strtok(buf, " \t\r\n"); p != NULL && n < 63; p = strtok(NULL, " \t\r\n")) {
                list[n++] = p;
            }
        } else {
            list[n++] = argv[i];
        }
    }
    list[n] = NULL;
    *out = list;
    return n;
}

#ifdef CARMA_BUILDER_PLAT
#include "xb_plat.h"
#define main carma_builder_main /* the builder's start is port/xb_boot.c's */
#endif

int main(int argc, char* argv[]) {
    static char* args[64];
    int n = 0;
    int i;
    int result;
    const char* script = NULL;

    setvbuf(stdout, NULL, _IOLBF, 0);
    argc = expand_args(argc, argv, &argv);
    args[n++] = argv[0];
    args[n++] = "--platform";
    args[n++] = "carma";
    args[n++] = "--no-signal-handler";
    for (i = 1; i < argc && n < 56; i++) {
        if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            script = argv[++i];
        } else if (strcmp(argv[i], "--shots") == 0 && i + 1 < argc) {
            host_shot_dir = argv[++i];
        } else if (strcmp(argv[i], "--frame-ms") == 0 && i + 1 < argc) {
            carma_frame_ms = (unsigned)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--max-frames") == 0 && i + 1 < argc) {
            host_max_frames = (unsigned)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--heap-limit") == 0 && i + 1 < argc) {
            carma_heap_limit = (size_t)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--alloc-log") == 0) {
            carma_alloc_log = 1;
        } else if (strcmp(argv[i], "--freeze-at-start") == 0) {
            extern int carma_freeze_at_start; /* plat_host.c */
            carma_freeze_at_start = 1;
#ifdef CARMA_EMU
        } else if (strcmp(argv[i], "--alloc-profile") == 0 && i + 1 < argc) {
            carma_alloc_profile = argv[++i];
#endif
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            extern unsigned carma_host_seed; /* plat_host.c */
            carma_host_seed = (unsigned)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--monkey") == 0 && i + 1 < argc) {
            extern unsigned carma_monkey_seed; /* host_monkey.c, these three */
            carma_monkey_seed = (unsigned)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--race-frames") == 0 && i + 1 < argc) {
            extern unsigned carma_monkey_frames;
            carma_monkey_frames = (unsigned)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--play") == 0 && i + 1 < argc) {
            extern const char* carma_monkey_play;
            carma_monkey_play = argv[++i];
        } else if (strcmp(argv[i], "--massacre") == 0 && i + 1 < argc) {
            extern unsigned carma_massacre;
            carma_massacre = (unsigned)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--materials") == 0) {
            extern int carma_materials; /* host_probe.c */
            carma_materials = 1;
        } else if (strcmp(argv[i], "--draw-materials") == 0) {
            extern int carma_draw_materials; /* host_probe.c */
            carma_draw_materials = 1;
        } else if (strcmp(argv[i], "--endless") == 0) {
            extern int carma_monkey_endless;
            carma_monkey_endless = 1;
#if CARMA_PRINTER
        } else if (strcmp(argv[i], "--no-time-limit") == 0) {
            carma_no_time_limit = 1;
#endif
#ifdef CARMA_WRITE_TRACK
        } else if (strcmp(argv[i], "--write-track") == 0) {
            carma_write_track = 1;
        } else if (strcmp(argv[i], "--read-track") == 0) {
            carma_write_track = 1;
            carma_read_track = 1;
        } else if (strcmp(argv[i], "--write-statics") == 0) {
            carma_write_track = 1;
            carma_write_statics = 1;
        } else if (strcmp(argv[i], "--write-enforce") == 0 && i + 1 < argc) {
            carma_write_track = 1;
            carma_write_enforce = argv[++i];
#endif
        } else {
            args[n++] = argv[i];
        }
    }
    if (script != NULL && script_load(script) < 0) {
        return 2;
    }
    if (script != NULL) {
        n += script_args(args + n, 60 - n);
    }
    args[n++] = "-nosound";
    args[n++] = "-noreplay";
    args[n++] = "-nocutscenes";
    args[n] = NULL;

    if (script != NULL && host_max_frames < script_last_frame() + 1) {
        host_max_frames = script_last_frame() + 1;
    }
    {
        extern unsigned carma_monkey_seed, carma_monkey_frames;
        if (carma_monkey_seed != 0) {
            host_max_frames += carma_monkey_frames;
        }
    }
    result = Harness_Init(&n, args);
    if (result != 0) {
        return result;
    }
    result = original_main(n, args);
    Harness_Quit();
    carma_mem_report("end");
    return result;
}
