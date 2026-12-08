// Hooks between the engine and the Prusa xBuddy platform layer (platform/xbuddy).
// Every use in the engine is inside #ifdef XBUDDY.
#ifndef I_XBUDDY_H
#define I_XBUDDY_H

#include <stdbool.h>

// The firmware version, from the file VERSION (the Makefile passes it).
#ifndef XB_VERSION
#define XB_VERSION "?"
#endif

// Extra per-tic input (knob turning, knob clicks, touch weapon change, the test cheat),
// merged into the ticcmd by G_BuildTiccmd.
typedef struct
{
    short angleturn;      // added to cmd->angleturn (65536 = 360 degrees, + = left)
    unsigned char clicks; // knob clicks since the last tic: each fires one shot, or uses
    bool weapon_next;
    bool god_mode;        // the touch test cheat (input.c): god mode on/off, in a level only
} xb_ticcmd_extra_t;

void I_XBuddyTiccmd(xb_ticcmd_extra_t* extra);

// Touch screen found? (the controls page shows the touch controls only then)
bool I_XBuddyHasTouch(void);

// The player confirmed "quit": reboot into the bootloader (flash firmware from USB).
void I_XBuddyQuit(void);

// Play the PC speaker version (DP* lump) of a sound effect on the display speaker.
void I_XBuddyPlayEffect(int sfx_id);

// p_prusament.c: the fanfare (the music waits for it, then goes on).
void I_XBuddyPlayFanfare(void);
#ifdef XB_HIRES
// prusa_doomed: strip s of the hi-res 3D view is in the frame buffer: to the display.
void I_XBuddyPushStrip(int s);
#endif

// m_cheat.c: god mode on/off with Doom's message, the IDDQD cheat (for the touch test cheat).
void C_XBuddyGodMode(void);

// p_pspr.c: number of shots fired so far (P_FireWeapon calls).
extern unsigned int xb_shots_fired;

struct player_s;
// p_map.c: should a click that starts now "use" (door, switch, respawn) rather than fire?
// turn = angle the current ticcmd adds before it runs (angle_t units).
bool P_XBuddyClickUses(struct player_s* player, unsigned int turn);

// m_menu.c: ask "quit to bootloader?" (the knob was held for 10 s).
void M_XBuddyQuitPrompt(void);

#endif
