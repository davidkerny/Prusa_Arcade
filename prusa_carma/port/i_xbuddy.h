// prusa_duke3d: hooks between the engine and the board layer (platform/xbuddy).
// platform/xbuddy/input.c fills xb_ticcmd_extra_t (as in prusa_doomed);
// the port will turn it into Duke3D moves (not written yet).
#ifndef I_XBUDDY_H
#define I_XBUDDY_H

#include <stdbool.h>

// Extra per-tic input (knob turning, knob clicks, touch weapon change, the test cheat).
typedef struct
{
    short angleturn;      // 65536 = 360 degrees, + = left
    unsigned char clicks; // knob clicks since the last tic: each fires one shot, or uses
    bool weapon_next;
    bool god_mode;        // the touch test cheat (input.c): god mode on/off, in a level only
} xb_ticcmd_extra_t;

void I_XBuddyTiccmd(xb_ticcmd_extra_t* extra);

#endif
