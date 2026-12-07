//
//      ID Engine
//      ID_SD.h - Sound Manager Header
//
//      prusa_wolf3d: rewritten for the printer's speaker (port/sd.c). Sound effects are
//      the PC speaker versions, music the AdLib songs turned into notes for one square
//      wave (tools/wolf_data.py, ../platform/xbuddy/audio.c). No digitized sounds.
//
#ifndef __ID_SD_H_
#define __ID_SD_H_

#define TickBase        70      // 70Hz per tick - used as a base for timer 0

typedef enum
{
    sdm_Off,
    sdm_PC,sdm_AdLib,
} SDMode;

typedef enum
{
    smm_Off,smm_AdLib
} SMMode;

typedef enum
{
    sds_Off,sds_PC,sds_SoundSource,sds_SoundBlaster
} SDSMode;

typedef struct
{
    int valid;
    fixed globalsoundx, globalsoundy;
} globalsoundpos;

#define MIX_CHANNELS 1

extern  globalsoundpos channelSoundPos[MIX_CHANNELS];
extern  boolean         AdLibPresent,
                        SoundSourcePresent,
                        SoundBlasterPresent,
                        SoundPositioned;
extern  SDMode          SoundMode;
extern  SDSMode         DigiMode;
extern  SMMode          MusicMode;
extern  int             DigiMap[];
extern  int             DigiChannel[];

#define GetTimeCount()  ((SDL_GetTicks()*7)/100)

void            Delay (int32_t wolfticks);

extern  void    SD_Startup(void),
                SD_Shutdown(void);

extern  void    SD_PositionSound(int leftvol,int rightvol);
extern  int     SD_PlaySound (int sound);
extern  void    SD_SetPosition(int channel, int leftvol,int rightvol);
extern  void    SD_StopSound(void),
                SD_WaitSoundDone(void);

extern  void    SD_StartMusic(int chunk);
extern  void    SD_ContinueMusic(int chunk, int startoffs);
extern  void    SD_MusicOn(void),
                SD_FadeOutMusic(void);
extern  int     SD_MusicOff(void);

extern  boolean SD_MusicPlaying(void);
extern  boolean SD_SetSoundMode(SDMode mode);
extern  boolean SD_SetMusicMode(SMMode mode);
extern  word    SD_SoundPlaying(void);

extern  void    SD_SetDigiDevice(SDSMode);
extern  void    SD_PrepareSound(int which);

#endif
