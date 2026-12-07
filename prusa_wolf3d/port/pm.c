// prusa_wolf3d: the page manager (engine/id_pm.h): VSWAP's walls and sprites, used in
// flash where tools/wolf_data.py put them.
#include "wl_def.h"

word ChunksInFile;
word PMSpriteStart;
word PMSoundStart;

static const byte emptypage[PMPageSize]; // pages a data set doesn't have (never drawn)

void PM_Startup (void)
{
    ChunksInFile = CA_NumPages();
    PMSpriteStart = CA_SpriteStart();
    PMSoundStart = ChunksInFile;  // no digitized sounds
}

void PM_Shutdown (void) {}

uint32_t PM_GetPageSize (int page)
{
    uint32_t len;
    CA_Page(page, &len);
    return len;
}

byte *PM_GetPage (int page)
{
    const byte *p = CA_Page(page, NULL);
    return (byte *)(p ? p : emptypage);
}
