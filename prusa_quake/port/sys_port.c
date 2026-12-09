/*
 prusa_quake: the engine's system, video and input layer (replaces vid_sdl.c / sys_*.c),
 the same on the printer and in the PC test. The platform below is port/plat.h.
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "quakedef.h"
#include "d_local.h"
#include "plat.h"
#include <stdarg.h>

byte displayBuffer[320 * DRAW_BUFFER_HEIGHT];          // the 3D view; the status bar rows are in aux_buffer
static byte cur_palette[768];

port_render_stats_t port_render_stats;

// prusa_quake: newlib-nano's rand() mallocs its state on first use and asserts when that
// fails; the printer has no heap (0.1.0 boot loop). Same LCG as newlib's, no allocation.
static unsigned long long rand_next = 1;
int rand(void)
{
    rand_next = rand_next * 6364136223846793005ULL + 1;
    return (int) ((rand_next >> 32) & 0x7fffffff);
}

void srand(unsigned seed)
{
    rand_next = seed;
}

void port_check_sizes(void)
{
    STATIC_ASSERT(sizeof(nvmData_t) <= NVM_SIZE);
}

// --- system -----------------------------------------------------------------------------
void Sys_Error(char *error, ...)
{
    static char text[200];
    va_list ap;
    va_start(ap, error);
    vsnprintf(text, sizeof text, error, ap);
    va_end(ap);
    plat_fatal(text);
}

void port_fixme(const char *reason, int line, const char *file)
{
    // MG24Quake parks in while (1) FIXME(...) on fatal errors: the same place many times in a
    // row is fatal; anything else is a warning.
    static const char *last_file;
    static int last_line, repeats;
    repeats = (file == last_file && line == last_line) ? repeats + 1 : 0;
    last_file = file;
    last_line = line;
    if (repeats < 3)
        Sys_Printf("FIXME %s at %s:%d\n", reason, file, line);
    if (repeats > 1000)
        Sys_Error("%s (%s:%d)", reason, file, line);
}

void Sys_Printf(char *fmt, ...)
{
    static char text[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    plat_log(text);
}

void Sys_Quit(void)
{
    plat_quit();
}

float Sys_FloatTime(void)
{
    return plat_time_us() * 1e-6f;
}

void Sys_FileClose(int handle)
{
    (void) handle;
}

void Sys_LowFPPrecision(void)
{
}

void Sys_HighFPPrecision(void)
{
}

char *Sys_ConsoleInput(void)
{
    return 0;
}

// --- video ------------------------------------------------------------------------------
void VID_SetPalette(unsigned char *palette)
{
    byte pal[768];
    extMemGetDataFromAddress(pal, palette, sizeof pal);   // the base palette is in the pak
    if (memcmp(cur_palette, pal, sizeof cur_palette))
    {
        memcpy(cur_palette, pal, sizeof cur_palette);
        Sbar_Changed();   // the status bar is sent only when it changed: resend it
    }
}

void VID_ShiftPalette(unsigned char *palette)
{
    VID_SetPalette(palette);
}

void VID_Init(unsigned char *palette)
{
    vid.aspect = ((float) SCREEN_HEIGHT / (float) SCREEN_WIDTH) * (320.0f / 240.0f);
    vid.colormap = host_colormap;
    int fb;
    extMemGetDataFromAddress(&fb, (int *) vid.colormap + 2048, sizeof(fb));
    vid.fullbright = 256 - fb;
    vid.buffer = displayBuffer;
    vid.conbuffer = vid.buffer;
    VID_SetPalette(palette);
}

void VID_Shutdown(void)
{
}

void VID_Update(vrect_t *r)
{
#ifdef QUAKE_XFLASH
    if (_g->cls.signon == SIGNONS)
        port_level_ready();   // textureCacheBuffer is free here (the frame is drawn, not sent)
#endif
    pcache_playing(_g->cls.signon == SIGNONS && sv.active);   // stick reads from now on are misses
    plat_present(displayBuffer, r->height > DRAW_BUFFER_HEIGHT ? aux_buffer : 0, cur_palette);
}

void D_BeginDirectRect(int x, int y, byte *pbitmap, int width, int height)
{
}

void D_EndDirectRect(int x, int y, int width, int height)
{
}

// --- input ------------------------------------------------------------------------------
static float in_forward, in_side, in_yaw;

static void key_cb(int key, int down)
{
    static const char *const cmds[][2] = {   // PK_* in plat.h: actions without a key binding
        [PK_ATTACK - PK_BASE] = {"+attack\n", "-attack\n"},
        [PK_JUMP - PK_BASE] = {"+jump\n", "-jump\n"},
        [PK_NEXTWEAPON - PK_BASE] = {"impulse 10\n", 0},
    };
    if (key < PK_BASE)
        Key_Event(key, down);
    else if (key - PK_BASE < (int) (sizeof cmds / sizeof cmds[0]) && cmds[key - PK_BASE][!down])
        Cbuf_AddText(cmds[key - PK_BASE][!down]);
}

int port_in_game(void)
{
    return key_dest == key_game;
}

void Sys_SendKeyEvents(void)
{
    plat_input(key_cb, &in_forward, &in_side, &in_yaw);
}

void IN_Init(void)
{
}

void IN_Shutdown(void)
{
}

void IN_Commands(void)
{
}

// Analog input from the platform (touch joystick, knob): run speed, turned as told.
void IN_Move(usercmd_t *cmd)
{
    cmd->forwardmove += in_forward * cl_forwardspeed * 2.0f;   // always run
    cmd->sidemove += in_side * cl_sidespeed * 2.0f;
    _g->cl.viewangles[YAW] += in_yaw;
    in_forward = in_side = in_yaw = 0;
}
