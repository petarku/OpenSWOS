/* gcc -DSWOS_WORLDS=1 -include include/swos_platform.h -Iinclude
 * tests/challenge_groups_test.c src/challenge_groups.c src/team_stars.c -o <test> */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "challenge_groups.h"
#include "team_stars.h"
#include "world.h"

static WorldId world;
static const char *fingerprint = "cd1ce59c9df16481";
WorldId World_Current(void) { return world; }
const char *World_DataFingerprint(void) { return fingerprint; }
int8_t _avgTeamValues[128] = { 8, 16, 24, 32, 40, 48, 56, 64, 72, 80 };

int main(void)
{
    TeamFileEx team;
    memset(&team, 0, sizeof team);
    for (int i = 0; i < 16; i++) {
        team.team.playerNumbers[i] = i;
        team.players[i].price = 7; /* 4 stars */
    }
    assert(TeamStars_HalfStars(&team) == 8); /* exactly 4.00 */
    team.players[0].price = 8;
    assert(TeamStars_HalfStars(&team) == 9); /* 4.045..., unrounded */
    team.players[0].price = 7;
    for (int i = 0; i < 5; i++) team.players[i].price = 6;
    assert(TeamStars_HalfStars(&team) == 8); /* 83 / 22 = 3.7727... */
    team.players[5].price = 6;
    assert(TeamStars_HalfStars(&team) == 7); /* 82 / 22 = 3.7272... */
    team.players[15].price = 9;
    assert(TeamStars_HalfStars(&team) == 7); /* reserve does not count */

    for (int i = 0; i < 11; i++) team.players[i].price = 0;
    assert(TeamStars_HalfStars(&team) == 1); /* exactly 0.5 */
    team.players[0].price = 1;
    assert(TeamStars_HalfStars(&team) == 2); /* 0.545..., must not round down */

    for (world = WORLD_9697; world <= WORLD_2627; world++) {
        const ChallengeGroups *p = ChallengeGroups_Current();
        assert(p);
        for (int kind = 0; kind < 2; kind++) {
            unsigned char seen[65536] = { 0 };
            assert(p->offsets[kind][0] == 0);
            for (int g = 1; g <= 9; g++) {
                assert(p->offsets[kind][g] >= p->offsets[kind][g - 1]);
                for (int i = p->offsets[kind][g - 1]; i < p->offsets[kind][g]; i++) {
                    const uint16_t id = p->teams[kind][i];
                    assert(!seen[id]++);
                    assert(((id >> 8) >= 80 && (id >> 8) <= 85) == kind);
                    assert((id >> 8) != 72 && (id >> 8) != 100);
                }
            }
            if (!kind) assert(seen[0x4900]); /* USA is a club file, not custom */
            /* Thousands of full ladders: no self-draw, no repeats, no decreasing band. */
            for (unsigned run = 0; run < 2000; run++) {
                uint16_t used[7] = { p->teams[kind][run % p->offsets[kind][9]] };
                int previous = 1;
                for (int r = 0; r < 6; r++) {
                    int group;
                    assert(ChallengeGroups_Pick(p, kind, 1 + r, 1 + r, previous,
                        used, r + 1, run * 2654435761u + r, &used[r + 1], &group));
                    assert(group >= previous);
                    for (int i = 0; i <= r; i++) assert(used[i] != used[r + 1]);
                    previous = group;
                }
            }
        }
    }
    /* Empty requested category: nearest stronger pool, respecting the floor. */
    const uint16_t ids[] = { 1, 2 };
    const ChallengeGroups sparse = { { ids, ids },
        { {0,1,1,1,1,1,1,1,1,2}, {0,1,1,1,1,1,1,1,1,2} }, "" };
    uint16_t picked;
    int group;
    assert(ChallengeGroups_Pick(&sparse, 0, 8, 8, 8, 0, 0, 0, &picked, &group));
    assert(picked == 2 && group == 9);
    assert(!ChallengeGroups_Pick(&sparse, 0, 1, 1, 1, ids, 1, 0, &picked, &group));
    assert(!ChallengeGroups_Pick(&sparse, 0, 8, 8, 8, ids + 1, 1, 0, &picked, &group));
    assert(!ChallengeGroups_Pick(&sparse, 2, 1, 9, 1, 0, 0, 0, &picked, &group));
    world = WORLD_2627;
    fingerprint = "stale";
    assert(!ChallengeGroups_Current());
    world = WORLD_8485;
    assert(!ChallengeGroups_Current());
    puts("challenge groups: ratings, world separation, 8000 ladders, exclusions and fallback PASS");
    return 0;
}
