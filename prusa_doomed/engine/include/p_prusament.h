// prusa_doomed's easter egg: finishing the game unlocks a big Prusament spool (p_prusament.c).
#ifndef P_PRUSAMENT_H
#define P_PRUSAMENT_H

#include <stdbool.h>

#include "d_player.h"

// F_Ticker, when the finale text is over: unlock the spool and start again on the first map
// of the episode. false: no map to start, the end picture follows as usual.
bool P_PrusamentFinale(void);

// G_DoLoadLevel, once the level is set up: once unlocked, the spool waits in front of the
// player on the first map of the episode.
void P_SpawnPrusament(void);

// P_TouchSpecialThing: what the IDDQD and IDKFA cheats give.
void P_GivePrusament(player_t* player);

#endif
