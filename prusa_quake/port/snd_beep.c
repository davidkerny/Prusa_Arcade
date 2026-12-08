/*
 prusa_quake: Quake's sound calls on the printer's beeper (replaces snd_dma/mix/mem.c).

 There are no samples. Every sound name the game precaches maps to one of a few short
 square-wave effects (shot, explosion, pickup, pain, door ...); a sound that maps to
 nothing (ambience, idle grunts) stays silent. One effect at a time, as on a PC speaker:
 a new one replaces the one playing unless that one is more important and not over yet.
 Sounds far from the player are skipped.

 Effects are made on the fly as tone sequences in Doom's PC-speaker format (one tone index
 per 1/140 s, f = 175 Hz * 2^((i-1)/24)), played by plat_beep().
 Copyright (C) 2026 prusa_quake. GPL v2 or later.
 */
#include "quakedef.h"
#include "plat.h"

enum { FX_NONE, FX_SHOTGUN, FX_SSHOTGUN, FX_NAIL, FX_ROCKET, FX_GRENADE, FX_EXPLODE, FX_LIGHTNING,
       FX_AXE, FX_PICKUP, FX_HEALTH, FX_WEAPON, FX_POWER, FX_KEY, FX_PAIN, FX_DEATH, FX_JUMP,
       FX_DOOR, FX_LOCKED, FX_SECRET, FX_TELEPORT, FX_MESSAGE, FX_MENU, FX_ALERT, FX_ENEMY_FIRE,
       FX_ENEMY_HIT, FX_ENEMY_DIE, FX_SPLASH, FX_SWITCH, FX_COUNT };

// kind: 0 = sweep a -> b, 1 = noise a..b, 2 = arpeggio a, a+8, a+14 (major chord, up),
//       3 = two tones a / b alternating every 2 samples
typedef struct { uint8_t prio, len, a, b, kind; } fx_t;
static const fx_t fx[FX_COUNT] = {
    [FX_SHOTGUN]     = {5, 12, 60, 20, 1},
    [FX_SSHOTGUN]    = {5, 18, 56, 14, 1},
    [FX_NAIL]        = {3, 3, 90, 80, 0},
    [FX_ROCKET]      = {5, 14, 40, 70, 0},
    [FX_GRENADE]     = {5, 10, 50, 30, 0},
    [FX_EXPLODE]     = {6, 30, 40, 2, 1},
    [FX_LIGHTNING]   = {4, 14, 30, 34, 3},
    [FX_AXE]         = {3, 6, 70, 40, 0},
    [FX_PICKUP]      = {7, 9, 70, 0, 2},
    [FX_HEALTH]      = {7, 12, 58, 0, 2},
    [FX_WEAPON]      = {7, 15, 64, 0, 2},
    [FX_POWER]       = {8, 30, 50, 90, 0},
    [FX_KEY]         = {8, 18, 76, 0, 2},
    [FX_PAIN]        = {6, 10, 50, 26, 0},
    [FX_DEATH]       = {9, 50, 50, 1, 0},
    [FX_JUMP]        = {2, 5, 40, 56, 0},
    [FX_DOOR]        = {4, 20, 14, 22, 3},
    [FX_LOCKED]      = {5, 16, 20, 21, 3},
    [FX_SECRET]      = {8, 24, 52, 0, 2},
    [FX_TELEPORT]    = {7, 28, 30, 100, 0},
    [FX_MESSAGE]     = {7, 6, 84, 84, 0},
    [FX_MENU]        = {9, 3, 72, 72, 0},
    [FX_ALERT]       = {3, 10, 60, 72, 3},
    [FX_ENEMY_FIRE]  = {3, 7, 54, 30, 1},
    [FX_ENEMY_HIT]   = {2, 5, 44, 34, 0},
    [FX_ENEMY_DIE]   = {4, 16, 40, 10, 0},
    [FX_SPLASH]      = {2, 8, 70, 50, 1},
    [FX_SWITCH]      = {4, 4, 60, 60, 0},
};

// Sound name -> effect: first match wins; a pattern ending in '/' matches a folder.
static const struct { const char *name; uint8_t fx; } map[] = {
    {"weapons/guncock.wav", FX_SHOTGUN}, {"weapons/shotgn2.wav", FX_SSHOTGUN},
    {"weapons/rocket1i.wav", FX_NAIL}, {"weapons/spike2.wav", FX_NAIL},
    {"weapons/sgun1.wav", FX_ROCKET}, {"weapons/grenade.wav", FX_GRENADE},
    {"weapons/r_exp3.wav", FX_EXPLODE}, {"shambler/sboom.wav", FX_LIGHTNING},
    {"weapons/lstart.wav", FX_LIGHTNING}, {"weapons/lhit.wav", FX_LIGHTNING},
    {"weapons/ax1.wav", FX_AXE}, {"player/axhit", FX_ENEMY_HIT},
    {"weapons/pkup.wav", FX_WEAPON}, {"weapons/lock4.wav", FX_PICKUP},
    {"items/health1.wav", FX_HEALTH}, {"items/r_item", FX_HEALTH},
    {"items/damage", FX_POWER}, {"items/protect", FX_POWER}, {"items/inv", FX_POWER},
    {"items/suit", FX_POWER}, {"misc/power.wav", FX_POWER},
    {"items/", FX_PICKUP},
    {"misc/basekey.wav", FX_KEY}, {"misc/medkey.wav", FX_KEY}, {"misc/runekey.wav", FX_KEY},
    {"player/death", FX_DEATH}, {"player/udeath.wav", FX_DEATH}, {"player/h2odeath.wav", FX_DEATH},
    {"player/teledth1.wav", FX_DEATH}, {"player/gib.wav", FX_ENEMY_DIE},
    {"player/pain", FX_PAIN}, {"player/lburn", FX_PAIN}, {"player/drown", FX_PAIN},
    {"player/slimbrn", FX_PAIN},
    {"player/plyrjmp8.wav", FX_JUMP}, {"player/inh2o.wav", FX_SPLASH},
    {"misc/h2ohit1.wav", FX_SPLASH}, {"misc/outwater.wav", FX_SPLASH},
    {"doors/basetry.wav", FX_LOCKED}, {"doors/medtry.wav", FX_LOCKED}, {"doors/runetry.wav", FX_LOCKED},
    {"doors/", FX_DOOR}, {"plats/", FX_DOOR},
    {"buttons/", FX_SWITCH}, {"misc/trigger1.wav", FX_MESSAGE},
    {"misc/secret.wav", FX_SECRET}, {"misc/r_tele", FX_TELEPORT}, {"misc/talk.wav", FX_MESSAGE},
    {"misc/menu", FX_MENU},
    {"soldier/sattck1.wav", FX_ENEMY_FIRE}, {"enforcer/enfire.wav", FX_ENEMY_FIRE},
    {"ogre/ogsawatk.wav", FX_ENEMY_FIRE}, {"ogre/ogidle2.wav", FX_NONE}, {"dog/dattack1.wav", FX_ENEMY_FIRE},
    {"wizard/wattack.wav", FX_ENEMY_FIRE}, {"knight/sword", FX_ENEMY_FIRE},
    {"hknight/attack1.wav", FX_ENEMY_FIRE}, {"hknight/slash1.wav", FX_ENEMY_FIRE},
    {"shambler/sattck1.wav", FX_ENEMY_FIRE}, {"shambler/melee", FX_ENEMY_FIRE},
    {"zombie/z_shot1.wav", FX_ENEMY_FIRE}, {"shalrath/attack", FX_ENEMY_FIRE},
    {"boss1/throw.wav", FX_ENEMY_FIRE}, {"demon/djump.wav", FX_ENEMY_FIRE},
    {"/sight", FX_ALERT}, {"/dsight", FX_ALERT}, {"/ksight", FX_ALERT}, {"/wsight", FX_ALERT},
    {"/ssight", FX_ALERT}, {"/ogwake", FX_ALERT},
    {"death", FX_ENEMY_DIE}, {"/ddeath", FX_ENEMY_DIE}, {"/kdeath", FX_ENEMY_DIE},
    {"/ogdth", FX_ENEMY_DIE}, {"/sdeath", FX_ENEMY_DIE}, {"/wdeath", FX_ENEMY_DIE}, {"z_gib", FX_ENEMY_DIE},
    {"pain", FX_ENEMY_HIT}, {"/khurt", FX_ENEMY_HIT}, {"/shurt", FX_ENEMY_HIT}, {"z_hit", FX_ENEMY_HIT},
    {"/dhit", FX_ENEMY_HIT},
};

sfx_t *known_sfx;              // cl_parse.c computes indices from it
static sfx_t sfx_table[MAX_SFX];
static int num_sfx;
int total_channels;            // savegames store it
qboolean snd_initialized;
static vec3_t listener;
static int playing_prio;
static uint32_t playing_end_us;

#define HEAR_DIST 1000.0f      // units; farther sounds are not played

static int effect_for(const char *name)
{
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
    {
        const char *p = map[i].name;
        size_t n = strlen(p);
        if (p[0] == '/' || !strchr(p, '/'))
        {
            if (strstr(name, p))   // part of a name: "/sight", "pain"
                return map[i].fx;
        }
        else if (!strncmp(name, p, n))
            return map[i].fx;
    }
    return FX_NONE;
}

static void play(int e)
{
    static uint8_t seq[4 + 64];
    if (e <= FX_NONE || e >= FX_COUNT)
        return;
    const fx_t *f = &fx[e];
    uint32_t now = plat_time_us();
    if ((int32_t) (playing_end_us - now) > 0 && f->prio < playing_prio)
        return;
    int n = f->len < 64 ? f->len : 64;
    static uint32_t rnd = 12345;
    for (int i = 0; i < n; i++)
    {
        int t;
        switch (f->kind)
        {
            case 0: t = f->a + (f->b - f->a) * i / (n > 1 ? n - 1 : 1); break;
            case 1:
                rnd = rnd * 1103515245u + 12345u;
                t = f->a + (f->b - f->a) * i / n + (int) ((rnd >> 16) % 13) - 6;
                break;
            case 2: t = f->a + (const int[]) {0, 8, 14}[(i / 3) % 3]; break;
            default: t = (i / 2) & 1 ? f->b : f->a; break;
        }
        seq[4 + i] = t < 1 ? 1 : t > 127 ? 127 : t;
    }
    seq[0] = seq[1] = 0;
    seq[2] = n;
    seq[3] = 0;
    playing_prio = f->prio;
    playing_end_us = now + n * 1000000u / 140;
    plat_beep(seq, 4 + n, e);
}

void S_Init(void)
{
    known_sfx = sfx_table;
    snd_initialized = true;
}

void S_Startup(void) {}
void S_Shutdown(void) {}

sfx_t *S_PrecacheSound(char *name)
{
    for (int i = 0; i < num_sfx; i++)
        if (sfx_table[i].effect == effect_for(name))
            return &sfx_table[i];   // sounds with the same effect share an entry
    if (num_sfx == MAX_SFX)
        Sys_Error("S_PrecacheSound: too many sounds");
    sfx_table[num_sfx].effect = effect_for(name);
    return &sfx_table[num_sfx++];
}

void S_TouchSound(char *name) { (void) name; }
void S_ClearPrecache(void) {}
void S_BeginPrecaching(void) {}
void S_EndPrecaching(void) {}

void S_StartSound(int entnum, int entchannel, sfx_t *sfx, vec3_t origin, float fvol, float attenuation)
{
    (void) entchannel;
    if (!sfx || fvol <= 0)
        return;
    if (entnum != _g->cl.viewentity && attenuation > 0)
    {
        vec3_t d;
        VectorSubtract(origin, listener, d);
        if (DotProduct(d, d) > HEAR_DIST * HEAR_DIST)
            return;
    }
    play(sfx->effect);
}

void S_LocalSound(char *s)
{
    play(effect_for(s));
}

void S_StaticSound(int sfx_idx, vec3_t origin, float vol, float attenuation)
{
    (void) sfx_idx; (void) origin; (void) vol; (void) attenuation;   // ambient loops: silent
}

void S_StopSound(int entnum, int entchannel) { (void) entnum; (void) entchannel; }

void S_StopAllSounds(qboolean clear)
{
    (void) clear;
    playing_prio = 0;
    playing_end_us = plat_time_us();
    plat_beep(0, 0, 0);
}

void S_StopAllSoundsC(void)
{
    S_StopAllSounds(true);
}

void S_ClearBuffer(void) {}

void S_Update(vec3_t origin, vec3_t forward, vec3_t right, vec3_t up)
{
    (void) forward; (void) right; (void) up;
    VectorCopy(origin, listener);
}

void S_ExtraUpdate(void) {}
void S_AmbientOff(void) {}
void S_AmbientOn(void) {}
void S_Play(void) {}
void S_PlayVol(void) {}
void S_SoundList(void) {}
void S_SoundInfo_f(void) {}
