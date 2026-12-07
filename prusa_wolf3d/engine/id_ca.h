#ifndef __ID_CA_H_
#define __ID_CA_H_

// prusa_wolf3d: the cache manager reads the packed game data in flash (port/ca.c,
// tools/wolf_data.py): nothing is loaded into RAM but the two planes of the current map.

//===========================================================================

#define NUMMAPS         60
#define MAPPLANES       2       // XBUDDY: plane 2 is unused by the game (8 KB of RAM)

//===========================================================================

// XBUDDY: the map header as tools/wolf_data.py stores it, followed by the two planes
// (Carmack + RLEW compressed, as in GAMEMAPS)
typedef struct
{
    word     width,height;
    char     name[16];
    uint32_t planelength[MAPPLANES];
} maptype;

typedef struct
{
    word bit0,bit1;       // 0-255 is a character, > is a pointer to a node
} huffnode;

//===========================================================================

extern  word    *mapsegs[MAPPLANES];
extern  const maptype *mapheaderseg[NUMMAPS];
extern  const byte    *grsegs[NUMCHUNKS];

//===========================================================================

void CA_RLEWexpand (const word *source, word *dest, int32_t length, word rlewtag);

void CA_Startup (void);
void CA_Shutdown (void);

void CA_LoadAllSounds (void);   // XBUDDY: nothing to do, the sounds stay in flash

void CA_CacheMap (int mapnum);

// XBUDDY: the sound effect (PC speaker version, priority) and the music in the pack
const byte *CA_PCSound (int sound, word *priority, uint32_t *length);
const byte *CA_Music (int song, uint32_t *length);
// XBUDDY: a VSWAP page and its length (0: not in the data)
const byte *CA_Page (int page, uint32_t *length);
int CA_NumPages (void);
int CA_SpriteStart (void);

#endif
