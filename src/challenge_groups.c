#include "challenge_groups.h"
#include "world.h"
#include <string.h>

#include "generated/challenge_groups_9697.inc"
#if SWOS_WORLDS
#include "generated/challenge_groups_2627.inc"
#endif

const ChallengeGroups *ChallengeGroups_Current(void)
{
    switch (World_Current()) {
    case WORLD_9697: return &kChallengeGroups9697;
#if SWOS_WORLDS
    case WORLD_2627:
        return strcmp(World_DataFingerprint(), kChallengeGroups2627.fingerprint) == 0
            ? &kChallengeGroups2627 : 0;
#endif
    default: return 0;
    }
}

static int32_t excluded(uint16_t id, const uint16_t *ids, int32_t count)
{
    for (int32_t i = 0; i < count; i++)
        if (ids[i] == id)
            return 1;
    return 0;
}

static int32_t available(const ChallengeGroups *p, int32_t kind, int32_t low,
    int32_t high, const uint16_t *ids, int32_t count)
{
    int32_t n = 0;
    for (int32_t i = p->offsets[kind][low - 1]; i < p->offsets[kind][high]; i++)
        if (!excluded(p->teams[kind][i], ids, count))
            n++;
    return n;
}

int32_t ChallengeGroups_Pick(const ChallengeGroups *p, int32_t kind,
    int32_t low, int32_t high, int32_t minGroup, const uint16_t *ids,
    int32_t count, uint32_t random, uint16_t *team, int32_t *group)
{
    if (!p || kind < 0 || kind > 1 || low < 1 || high > 9 || low > high ||
        minGroup < 1 || minGroup > 9 || count < 0 || (count && !ids) || !team || !group)
        return 0;
    if (low < minGroup) low = minGroup;
    if (high < low) high = low;
    int32_t n = available(p, kind, low, high, ids, count);
    /* A half-star draw must stay exactly half-star, even if the only such
     * team is the player's own. Never silently upgrade the first round. */
    if (!n && low == 1 && high == 1)
        return 0;
    if (!n) {
        const int32_t first = low, last = high;
        for (int32_t distance = 1; distance < 9 && !n; distance++) {
            /* Prefer the stronger band when equally near. */
            if (last + distance <= 9) {
                low = high = last + distance;
                n = available(p, kind, low, high, ids, count);
            }
            if (!n && first - distance >= minGroup) {
                low = high = first - distance;
                n = available(p, kind, low, high, ids, count);
            }
        }
    }
    if (!n) return 0;
    int32_t pick = (int32_t)(random % (uint32_t)n);
    for (int32_t g = low; g <= high; g++)
        for (int32_t i = p->offsets[kind][g - 1]; i < p->offsets[kind][g]; i++)
            if (!excluded(p->teams[kind][i], ids, count) && pick-- == 0) {
                *team = p->teams[kind][i];
                *group = g;
                return 1;
            }
    return 0;
}
