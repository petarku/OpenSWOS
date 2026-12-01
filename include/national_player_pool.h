#ifndef NATIONAL_PLAYER_POOL_H
#define NATIONAL_PLAYER_POOL_H

/* Browse the current career's eligible players; selection uses the normal
 * national call-up result/pending-replacement contract in menus.c. */
void NationalPlayerPool_Show(void);

/* Drop the kept list: a match day was played or another career began (squads may differ). */
void NationalPlayerPool_Invalidate(void);

#endif
