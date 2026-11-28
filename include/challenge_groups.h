#ifndef CHALLENGE_GROUPS_H
#define CHALLENGE_GROUPS_H

#include "swos_types.h"

#define CHALLENGE_GROUP_COUNT 9
#define CHALLENGE_CLUBS 0
#define CHALLENGE_NATIONS 1

/* Prepared with the world's data, never calculated by the Amiga. Each ID is
 * (team file << 8) | ordinal. Offsets delimit nine half-star groups. */
typedef struct ChallengeGroups {
    const uint16_t *teams[2];
    uint16_t offsets[2][CHALLENGE_GROUP_COUNT + 1];
    const char *fingerprint;
} ChallengeGroups;

/* NULL for a world whose pools have not been prepared for this build. */
const ChallengeGroups *ChallengeGroups_Current(void);
/* Pick an unused team from a rating range (1..9 half-stars). If empty, use
 * the nearest available group, never below minGroup. All teams in the chosen
 * range have equal probability. An exact group-1 request never falls back:
 * no eligible half-star team returns 0. random comes from the cup's RNG. */
int32_t ChallengeGroups_Pick(const ChallengeGroups *groups, int32_t kind,
    int32_t low, int32_t high, int32_t minGroup, const uint16_t *excluded,
    int32_t excludedCount, uint32_t random, uint16_t *team, int32_t *group);

#endif
