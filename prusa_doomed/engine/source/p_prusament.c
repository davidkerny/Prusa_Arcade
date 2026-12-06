// prusa_doomed's easter egg, so that it is worth finishing the game: a big Prusament spool.
//
// When the finale text of the last map is over, the game starts again on the first map, and
// the spool waits in front of the player. Picking it up gives what the IDDQD and IDKFA
// cheats give: god mode, every weapon the WAD has, full ammo, armour and all keys.
//
// The unlock is a flag in RAM (_g->prusament): it lasts until the printer is switched off
// and is never saved anywhere. Without XBUDDY nothing calls this file.
//
// GNU GPL v2 or later, like the engine.

#include "doomstat.h"
#include "g_game.h"
#include "i_xbuddy.h"
#include "info.h"
#include "m_fixed.h"
#include "p_inter.h"
#include "p_map.h"
#include "p_maputl.h"
#include "p_mobj.h"
#include "p_prusament.h"
#include "r_main.h"
#include "tables.h"

#include "global_data.h"

#define SPOOL_STEP  (16*FRACUNIT) // smaller than its radius: it can't skip over a wall
#define SPOOL_STEPS 5             // so it waits at most 80 units ahead
#define SPOOL_SEEN  3             // ahead if it gets at least this far, else the best way

bool P_PrusamentFinale(void)
{
    const int map = G_FirstMapInWad(_g->gameepisode);

    if (!map || _g->demoplayback)
        return false;

    _g->prusament = true;
    G_DeferedInitNew(_g->gameskill, _g->gameepisode, map);
    return true;
}

// How many steps of SPOOL_STEP the spool gets from (x, y) towards angle an: free of walls
// and solid things, room for its height, no step up or down and no ledge the player could
// not walk over. Only checks, nothing moves. *x, *y, *z: where it ends up.
static int P_SpoolSteps(mobj_t* spool, angle_t an, fixed_t* x, fixed_t* y, fixed_t* z)
{
    const fixed_t dx = FixedMul(SPOOL_STEP, finecosine[an >> ANGLETOFINESHIFT]);
    const fixed_t dy = FixedMul(SPOOL_STEP, finesine[an >> ANGLETOFINESHIFT]);
    int steps = 0;

    while (steps < SPOOL_STEPS &&
           P_CheckPosition(spool, *x + dx, *y + dy) &&
           _g->tmceilingz - _g->tmfloorz >= spool->height &&
           D_abs(_g->tmfloorz - *z) <= 24*FRACUNIT &&
           _g->tmfloorz - _g->tmdropoffz <= 24*FRACUNIT)
    {
        *x += dx;
        *y += dy;
        *z = _g->tmfloorz;
        steps++;
    }

    return steps;
}

void P_SpawnPrusament(void)
{
    // ahead first, then a little to the sides, then behind the player
    static const angle_t turns[] = {0, ANG45, -ANG45, ANG90, -ANG90, ANG180};
    mobj_t* const pmo = _g->player.mo;

    if (!_g->prusament || _g->demoplayback || !pmo ||
        _g->gamemap != G_FirstMapInWad(_g->gameepisode))
        return;

    mobj_t* const spool = P_SpawnMobj(pmo->x, pmo->y, ONFLOORZ, MT_PRUSAMENT);
    fixed_t bx = spool->x, by = spool->y, bz = spool->z;
    int best = 0;

    // It starts inside the player: not solid meanwhile, or every check would fail.
    pmo->flags &= ~MF_SOLID;
    for (unsigned i = 0; i < sizeof(turns) / sizeof(turns[0]) && best < SPOOL_SEEN; i++)
    {
        fixed_t x = spool->x, y = spool->y, z = spool->z;
        const int steps = P_SpoolSteps(spool, pmo->angle + turns[i], &x, &y, &z);

        if (steps > best)
        {
            best = steps;
            bx = x;
            by = y;
            bz = z;
        }
    }
    pmo->flags |= MF_SOLID;
    P_MapEnd();  // no stale tmthing

    // Only the blockmap and sector links move: no special lines are crossed on the way.
    P_UnsetThingPosition(spool);
    spool->x = bx;
    spool->y = by;
    P_SetThingPosition(spool);
    spool->z = spool->floorz = bz;
    spool->ceilingz = spool->sector->ceilingheight;

    _g->player.message = "GRAB THE PRUSAMENT SPOOL!";
}

// Weapons whose sprites are not in the WAD (plasma gun and BFG in the shareware one, the
// super shotgun outside Doom II) are left out, like IDKFA does.
static bool P_WeaponInWad(weapontype_t w)
{
    return _g->sprites[states[weaponinfo[w].readystate].sprite].numframes > 0;
}

void P_GivePrusament(player_t* player)
{
    // the best weapon first: it is the one in the hands afterwards
    static const weapontype_t best_first[] = {
        wp_bfg, wp_plasma, wp_missile, wp_chaingun, wp_supershotgun, wp_shotgun, wp_chainsaw,
    };
    int i;

    // IDDQD (switched on, not toggled like the cheat)
    player->cheats |= CF_GODMODE;
    player->health = player->mo->health = god_health;

    // IDKFA
    if (!player->backpack)
    {
        for (i = 0; i < NUMAMMO; i++)
            player->maxammo[i] *= 2;
        player->backpack = true;
    }
    player->armorpoints = idfa_armor;
    player->armortype = idfa_armor_class;

    for (i = 0; i < NUMWEAPONS; i++)
        if (P_WeaponInWad(i))
        {
            player->weaponowned[i] = true;
            if (weaponinfo[i].ammo != am_noammo)
                player->ammo[weaponinfo[i].ammo] = player->maxammo[weaponinfo[i].ammo];
        }

    for (i = 0; i < NUMCARDS; i++)
        player->cards[i] = true;

    for (i = 0; i < (int)(sizeof(best_first) / sizeof(best_first[0])); i++)
        if (player->weaponowned[best_first[i]])
        {
            if (player->readyweapon != best_first[i])
                player->pendingweapon = best_first[i];
            break;
        }

    player->message = "PRUSAMENT! IDDQD + IDKFA";
    I_XBuddyPlayFanfare();
}
