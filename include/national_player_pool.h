#ifndef NATIONAL_PLAYER_POOL_H
#define NATIONAL_PLAYER_POOL_H

#include "swos_types.h"

/* Browse the current career's eligible players; selection uses the normal
 * national call-up result/pending-replacement contract in menus.c. */
void NationalPlayerPool_Show(void);

/* ADD PLAYER's ALL PLAYERS (its add type: HOME is 0, ABROAD 1, a mod's pick 2) */
#define NATIONAL_ADD_ALL_PLAYERS 3

/* Build the list now if it is not kept (every team file unpacked), `progress` told the percent
 * done as it goes (NULL: nothing). 0 when short of memory. */
int32_t NationalPlayerPool_Build(void (*progress)(int32_t percent));

/* Drop the kept list: a match day was played or another career began (squads may differ). */
void NationalPlayerPool_Invalidate(void);

#endif
