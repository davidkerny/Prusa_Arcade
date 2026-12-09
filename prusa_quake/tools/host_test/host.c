/*
 prusa_quake PC test: the engine with port/sys_port.c on a PC, headless.

   qhost <converted pak> <shot dir> <script>

 The clock is virtual: every pass of the main loop is FRAME_US, so runs are repeatable.
 Script lines (one per line, '#' comments):
   wait <seconds>              run the game
   cmd <console command>       e.g. "map e1m1", "god", "impulse 9", "timedemo demo1"
   key <name|code> <0|1>       Quake key event (names: up down left right ctrl space esc enter shift)
   move <forward> <side> <yaw per frame>    analog input held until changed
   shot <name>                 screenshot shots/<name>.ppm (480x320, as on the display)
   expect_map <name>           fail unless the server runs that map
   mem                         log memory use
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "quakedef.h"
#include "plat.h"
#include "xcache.h"
#include "host_plat.h"
#undef malloc
#undef free
#undef calloc
#undef realloc
#undef strdup
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_US 50000u   // 20 fps

static uint32_t now_us;
static const char *shot_dir;
static FILE *script;
static float mv_forward, mv_side, mv_yaw;
static int fails;
static uint8_t screen[320 * 200];
static uint8_t screen_pal[768];
static uint32_t frames;

uint32_t plat_time_us(void)
{
    return now_us;
}

void plat_step(const char *name, uint32_t progress)
{
    (void) name, (void) progress;
}

void plat_log(const char *msg)
{
    fputs(msg, stdout);
}

void plat_fatal(const char *msg)
{
    printf("*** FATAL: %s\n", msg);
    fflush(stdout);
    exit(2);
}

void plat_quit(void)
{
    if (getenv("QHOST_XDELETE"))   // the printer's "clean exit": delete the xFLASH cache
    {
        static uint32_t scratch[XCACHE_SCRATCH / 4];
        printf("xflash delete: %d\n", xcache_delete(scratch));
    }
    printf("quit\n");
    exit(fails ? 1 : 0);
}

void plat_present(const uint8_t *view, const uint8_t *bottom, const uint8_t *pal)
{
    memcpy(screen, view, 320 * VIEW_ROWS);
    if (bottom)
        memcpy(screen + 320 * VIEW_ROWS, bottom, 320 * (200 - VIEW_ROWS));
    memcpy(screen_pal, pal, 768);
    frames++;
}

static void write_shot(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", shot_dir, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        plat_fatal("cannot write screenshot");
    fprintf(f, "P6\n320 200\n255\n");
    for (int i = 0; i < 320 * 200; i++)
        fwrite(&screen_pal[screen[i] * 3], 1, 3, f);
    fclose(f);
    printf("snap %s\n", name);
}

static const struct { const char *name; int key; } keynames[] = {
    {"up", K_UPARROW}, {"down", K_DOWNARROW}, {"left", K_LEFTARROW}, {"right", K_RIGHTARROW},
    {"ctrl", K_CTRL}, {"space", K_SPACE}, {"esc", K_ESCAPE}, {"enter", K_ENTER}, {"shift", K_SHIFT},
};

static int pending_key = -1, pending_down;

void plat_input(plat_key_cb cb, float *forward, float *side, float *yaw)
{
    if (pending_key >= 0)
    {
        cb(pending_key, pending_down);
        pending_key = -1;
    }
    *forward = mv_forward;
    *side = mv_side;
    *yaw += mv_yaw;
}

static void run_for(float seconds)
{
    uint32_t end = now_us + (uint32_t) (seconds * 1e6f);
    static float oldtime;
    while (now_us < end)
    {
        now_us += FRAME_US;
        float newtime = Sys_FloatTime();
        Host_Frame(newtime - oldtime);
        oldtime = newtime;
    }
}

// one script step; returns 0 at the end
extern int r_outofsurfaces;
static int step(void)
{
    char line[256];
    if (!fgets(line, sizeof line, script))
        return 0;
    line[strcspn(line, "\r\n")] = 0;
    char *arg = strchr(line, ' ');
    if (arg)
        *arg++ = 0;
    else
        arg = "";
    if (!line[0] || line[0] == '#')
        return 1;
    if (!strcmp(line, "wait"))
        run_for(atof(arg));
    else if (!strcmp(line, "cmd"))
    {
        printf("cmd %s\n", arg);
        Cbuf_AddText(arg);
        Cbuf_AddText("\n");
    }
    else if (!strcmp(line, "key"))
    {
        char name[32];
        int down = 0, key = -1;
        sscanf(arg, "%31s %d", name, &down);
        for (unsigned i = 0; i < sizeof keynames / sizeof keynames[0]; i++)
            if (!strcmp(name, keynames[i].name))
                key = keynames[i].key;
        if (key < 0)
            key = name[1] ? atoi(name) : name[0];
        pending_key = key;
        pending_down = down;
        run_for(FRAME_US * 2e-6f);  // let the engine see it
    }
    else if (!strcmp(line, "move"))
        sscanf(arg, "%f %f %f", &mv_forward, &mv_side, &mv_yaw);
    else if (!strcmp(line, "shot"))
        write_shot(arg);
    else if (!strcmp(line, "expect_map"))
    {
        int ok = sv.active && !strcmp(sv.name, arg);
        printf("level %s %s\n", arg, ok ? "ok" : "*** FAILED");
        if (!ok)
            fails++;
    }
    else if (!strcmp(line, "mem"))
    {
        extern int getZoneRemainingSize(void);
        pcache_stats_t *p = &pcache_stats;
        printf("mem %s zone_free %d engine_flash %d level_free %d resident %u models %u+%u streamed/%u B skipped %u usb %u reads %u misses %u/%u B erases %u commons %u+%u ranges %u/%u not_resident %u surfs %d spans %d overflows %d outofsurf %d fetches %u\n",
               sv.name, getZoneRemainingSize(), pcache_engine_used(), pcache_level_free(), p->resident_bytes,
               p->models_loaded, p->models_streamed, p->model_bytes, p->models_skipped, p->usb_bytes, p->usb_reads, p->misses,
               p->miss_bytes, p->erases, p->engine_common, p->pak_common, p->max_ranges, p->no_ranges, p->not_resident, port_render_stats.max_surfaces,
               port_render_stats.max_spans, port_render_stats.span_overflows, r_outofsurfaces, p->play_fetches);
        memset(&port_render_stats, 0, sizeof port_render_stats);
        {
            extern uint32_t host_xf_reads, host_xf_read_bytes, host_xf_progs, host_xf_erases;
            printf("xflash %s: %s; level data %u B; play reads %u calls %u B; total reads %u / %u B, programs %u, erases %u\n",
                   sv.name, xcache.msg, p->x_bytes, xcache.read_calls, xcache.read_bytes, host_xf_reads,
                   host_xf_read_bytes, host_xf_progs, host_xf_erases);
            xcache.read_calls = xcache.read_bytes = 0;
        }
        printf("need %s engine %u light %u tex %u models %u (frames %u skins %u) other_resident %u\n", sv.name,
               pcache_engine_used(), p->need_light, p->need_tex, p->need_models, p->need_frames, p->need_skins, p->pak_common);
        if (p->models_skipped || p->misses)
            printf("note %s: stick reads while playing (data not in the flash cache)\n", sv.name);
    }
    else
    {
        printf("*** bad script line: %s\n", line);
        fails++;
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 4)
    {
        fprintf(stderr, "usage: %s pak shotdir script\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    void port_data_init(uint32_t pak_size);
    port_data_init(host_pak_open(argv[1]));
    shot_dir = argv[2];
    script = fopen(argv[3], "r");
    if (!script)
        plat_fatal("no script");
    Z_Init();
    rand();   // as MG24Quake's main: rand() allocates once, before anything else
    Cvar_Init();
    memset(_g, 0, sizeof(global_data_t));
    Host_Init(NULL);
    while (step())
        ;
    if (getenv("QHOST_XDELETE"))   // the printer's "clean exit": delete the xFLASH cache
    {
        static uint32_t scratch[XCACHE_SCRATCH / 4];
        printf("xflash delete: %d\n", xcache_delete(scratch));
    }
    printf("%s frames %u\n", fails ? "*** FAILED" : "OK", frames);
    return fails ? 1 : 0;
}
