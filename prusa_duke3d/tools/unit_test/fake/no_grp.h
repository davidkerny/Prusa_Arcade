// Stand-in for the headers the build generates from the user's GRP (level_defs.h, con_defs.h,
// tables.h; the Makefile copies it under those names): what engine.c, display.c and
// duke_port.c need to compile for colour_test.c. No game data; the linker drops the code that
// would use the tables.
#ifndef NO_GRP_H
#define NO_GRP_H
#include <stdint.h>
#define ATOMIC_EDITION 0
#define XB_MAXSECTORS 8
#define XB_MAXWALLS 8
#define NUM_SOUNDS 1
#define MAXSCRIPTSIZE 1
#define LABEL_CNT 1
extern const uint16_t sqrtable[4096], shlookup[4096 + 256];
extern const short radarang[1280];
extern const uint8_t britable[16][64]; // colour_test.c's
#endif
