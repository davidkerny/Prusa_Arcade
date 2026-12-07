// prusa_wolf3d: the sound manager (engine/id_sd.h) on the printer's speaker.
//
// One sound at a time, as on the PC speaker: a new sound replaces the one playing unless
// that one has a higher priority (Wolf's own rule). The music keeps its time underneath
// and comes back when the effect is over (../platform/xbuddy/audio.c).
#include "wl_def.h"
#include "xb_port.h"

globalsoundpos channelSoundPos[MIX_CHANNELS];
boolean AdLibPresent, SoundSourcePresent, SoundBlasterPresent, SoundPositioned;
SDMode  SoundMode;
SDSMode DigiMode;
SMMode  MusicMode;
int     DigiMap[LASTSOUND];
int     DigiChannel[STARTMUSIC - STARTDIGISOUNDS];

#define SFX_VOLUME 15

static uint32_t sound_end_ms;   // the effect playing ends then
static word sound_priority;
static int song_playing = -1;   // music chunk, -1 = none

void Delay (int32_t wolfticks)
{
    if (wolfticks > 0)
        SDL_Delay((uint32_t)wolfticks * 100 / 7);
}

void SD_Startup (void)
{
    // The speaker plays the PC speaker effects; "AdLib" stands for the music.
    AdLibPresent = true;
    SoundSourcePresent = SoundBlasterPresent = false;
    for (int i = 0; i < LASTSOUND; i++)
        DigiMap[i] = -1;
}

void SD_Shutdown (void)
{
    xb_music_stop();
}

void SD_PrepareSound (int which) { (void)which; }
void SD_PositionSound (int leftvol, int rightvol) { (void)leftvol; (void)rightvol; }
void SD_SetPosition (int channel, int leftvol, int rightvol) { (void)channel; (void)leftvol; (void)rightvol; }
void SD_SetDigiDevice (SDSMode mode) { (void)mode; DigiMode = sds_Off; }

boolean SD_SetSoundMode (SDMode mode)
{
    SD_StopSound();
    SoundMode = mode == sdm_Off ? sdm_Off : sdm_PC;
    return true;
}

boolean SD_SetMusicMode (SMMode mode)
{
    SD_MusicOff();
    MusicMode = mode;
    return true;
}

word SD_SoundPlaying (void)
{
    return (int32_t)(sound_end_ms - xb_ticks_ms()) > 0 ? 1 : 0;
}

// Returns 0: there are no mixer channels to position (the speaker is mono).
int SD_PlaySound (int sound)
{
    if (SoundMode == sdm_Off || sound < 0 || sound >= LASTSOUND)
        return 0;
    word priority;
    uint32_t len;
    const byte *dp = CA_PCSound(sound, &priority, &len);
    if (!dp || len < 5)
        return 0;
    if (SD_SoundPlaying() && priority < sound_priority)
        return 0;
    const uint32_t samples = dp[2] | (dp[3] << 8);   // 140 per second
    sound_priority = priority;
    sound_end_ms = xb_ticks_ms() + samples * 1000 / 140 + 1;
    xb_sfx(dp, len, SFX_VOLUME);
    return 0;
}

void SD_StopSound (void)
{
    sound_end_ms = xb_ticks_ms();
    sound_priority = 0;
    xb_sfx(NULL, 0, 0);
}

void SD_WaitSoundDone (void)
{
    while (SD_SoundPlaying())
        SDL_Delay(5);
}

void SD_StartMusic (int chunk)
{
    SD_MusicOff();
    if (MusicMode != smm_AdLib)
        return;
    uint32_t len;
    const byte *midi = CA_Music(chunk - STARTMUSIC, &len);
    if (!midi)
        return;
    song_playing = chunk;
    xb_music_start(midi, len);
}

// The player can't jump into the middle of a song: it starts again from the top.
void SD_ContinueMusic (int chunk, int startoffs)
{
    (void)startoffs;
    SD_StartMusic(chunk);
}

void SD_MusicOn (void)
{
    xb_music_pause(false);
}

int SD_MusicOff (void)
{
    xb_music_stop();
    song_playing = -1;
    return 0;
}

void SD_FadeOutMusic (void)
{
    SD_MusicOff();
}

boolean SD_MusicPlaying (void)
{
    return song_playing >= 0;
}
