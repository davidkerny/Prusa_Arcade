// ID_PM.H
// prusa_wolf3d: the page manager on the packed data in flash (port/pm.c): walls and
// sprites are read where they are, the digitized sounds are not in the data.
#ifndef __ID_PM_H_
#define __ID_PM_H_

#define PMPageSize             (TEXTURESIZE * TEXTURESIZE)

#define PM_GetSpritePage(v)    PM_GetPage (PMSpriteStart + (v))

extern word ChunksInFile;
extern word PMSpriteStart;
extern word PMSoundStart;

void     PM_Startup (void);
void     PM_Shutdown (void);
uint32_t PM_GetPageSize (int page);
// Pages live in flash: the pointer is not const only for the engine's sake, never write.
byte     *PM_GetPage (int page);

#endif
