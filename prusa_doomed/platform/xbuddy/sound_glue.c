// Engine sound interface (i_sound.h): music plus the player's weapon sounds, all on the
// printer's beeper. s_sound.c (XBUDDY) picks the weapon sounds and calls
// I_XBuddyPlayEffect; the mixer interface below is not used.
#include "audio.h"
#include "sfx_synth.h"

#include "doomdef.h"
#include "global_data.h"
#include "i_sound.h"
#include "i_xbuddy.h"
#include "lprintf.h"
#include "sounds.h"
#include "w_wad.h"

// Lump names for musicenum_t (sounds.h), "D_" is prepended.
static const char *const music_names[NUMMUSIC] = {
    0,
    "E1M1", "E1M2", "E1M3", "E1M4", "E1M5", "E1M6", "E1M7", "E1M8", "E1M9",
    "E2M1", "E2M2", "E2M3", "E2M4", "E2M5", "E2M6", "E2M7", "E2M8", "E2M9",
    "E3M1", "E3M2", "E3M3", "E3M4", "E3M5", "E3M6", "E3M7", "E3M8", "E3M9",
    "INTER", "INTRO", "BUNNY", "VICTOR", "INTROA", "RUNNIN", "STALKS", "COUNTD",
    "BETWEE", "DOOM", "THE_DA", "SHAWN", "DDTBLU", "IN_CIT", "DEAD", "STLKS2",
    "THEDA2", "DOOM2", "DDTBL2", "RUNNI2", "DEAD2", "STLKS3", "ROMERO", "SHAWN2",
    "MESSAG", "COUNT2", "DDTBL3", "AMPIE", "THEDA3", "ADRIAN", "MESSG2", "ROMER2",
    "TENSE", "SHAWN3", "OPENIN", "EVIL", "ULTIMA", "READ_M", "DM2TTL", "DM2INT"
};

void I_InitSound(void) {}

int I_StartSound(int id, int channel, int vol, int sep) {
    (void)id; (void)vol; (void)sep;
    return channel;
}

int I_SoundIsPlaying(int channel) { (void)channel; return 0; }

// The shots and explosions sound like prusa_quake's (sfx_synth.c); the chainsaw keeps
// Doom's own PC speaker sounds (DP* lumps).
static int synth_effect(int sfx_id) {
    switch (sfx_id) {
    case sfx_pistol: return SYNTH_PISTOL; // the chaingun's too
    case sfx_shotgn: return SYNTH_SHOTGUN;
    case sfx_dshtgn: return SYNTH_SUPER_SHOTGUN;
    case sfx_rlaunc: return SYNTH_ROCKET;
    case sfx_barexp: return SYNTH_EXPLOSION;
    case sfx_plasma: return SYNTH_PLASMA;
    case sfx_bfg:    return SYNTH_BFG;
    case sfx_punch:  return SYNTH_PUNCH;
    default:         return SYNTH_NONE;
    }
}

void I_XBuddyPlayEffect(int sfx_id) {
    static short lump_of[NUMSFX]; // 0 = not looked up yet, -1 = not in the WAD
    if (sfx_id <= 0 || sfx_id >= NUMSFX || !S_sfx[sfx_id].name)
        return;
    const int synth = synth_effect(sfx_id);
    if (synth != SYNTH_NONE) {
        // sfx_play() keeps playing from the buffer: the next effect goes into the other one.
        static uint8_t buf[2][SYNTH_MAX_LEN];
        static int next;
        uint8_t *b = buf[next];
        next ^= 1;
        sfx_play(b, sfx_synth(synth, b, sizeof(buf[0])), _g->snd_SfxVolume);
        return;
    }
    if (!lump_of[sfx_id]) {
        char name[9];
        lsnprintf(name, sizeof(name), "DP%s", S_sfx[sfx_id].name);
        for (char *p = name; *p; p++)
            if (*p >= 'a' && *p <= 'z') *p -= 'a' - 'A';
        const int lump = W_CheckNumForName(name);
        lump_of[sfx_id] = (short)(lump >= 0 ? lump : -1);
    }
    if (lump_of[sfx_id] < 0)
        return;
    sfx_play((const uint8_t *)W_CacheLumpNum(lump_of[sfx_id]), W_LumpLength(lump_of[sfx_id]), _g->snd_SfxVolume);
}

void I_XBuddyPlayFanfare(void) {
    // It is music and a pickup sound at once: either volume is enough, so muting only one
    // of them keeps it.
    fanfare_play(_g->snd_MusicVolume > _g->snd_SfxVolume ? _g->snd_MusicVolume : _g->snd_SfxVolume);
}

void I_PlaySong(int handle, int looping) {
    (void)looping; // every song loops: on the printer the music should never stop
    if (handle <= mus_None || handle >= NUMMUSIC)
        return;
    char name[9];
    lsnprintf(name, sizeof(name), "D_%s", music_names[handle]);
    const int lump = W_CheckNumForName(name);
    if (lump < 0) {
        lprintf("music %s not in WAD", name);
        music_stop();
        return;
    }
    music_start((const uint8_t *)W_CacheLumpNum(lump), W_LumpLength(lump));
}

void I_PauseSong(int handle) { (void)handle; music_pause(true); }
void I_ResumeSong(int handle) { (void)handle; music_pause(false); }
void I_StopSong(int handle) { (void)handle; music_stop(); }
void I_SetMusicVolume(int volume) { music_set_volume(volume); }
void I_UpdateSound(void) {}
