/* gcc -DSWOS_WORLDS=1 -include include/swos_platform.h -Iinclude
 * tests/challenge_cup_save_test.c src/challenge_cup_save.c -o /tmp/challenge_save_test */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "challenge_cup_save.h"
#include "world.h"

static uint8_t file[6000];
static uint32_t file_size;
static int32_t fail_read, fail_write, allocations;
static WorldId world;
WorldId World_Current(void) { return world; }
void *swos_io_alloc(uint32_t n) { allocations++; return malloc(n); }
void swos_io_free(void *p) { if (p) allocations--; free(p); }
int swos_io_save(const uint8_t *name, const uint8_t *p, uint32_t n)
{
    (void)name;
    if (fail_write) return 1;
    assert(n <= sizeof file);
    memcpy(file, p, n); file_size = n;
    return 0;
}
int swos_io_load_alloc(const uint8_t *name, uint8_t **p, uint32_t *n)
{
    (void)name;
    if (fail_read) return 1;
    *p = swos_io_alloc(file_size); *n = file_size;
    memcpy(*p, file, file_size);
    return 0;
}

static void team(TeamFileEx *t, int32_t i)
{
    memset(t, 0, sizeof *t);
    t->team.countryNumber = 8;
    t->team.teamOrdinal = (uint8_t)i;
    t->team.globalTeamNumber = (int16_t)(0x1234 + i);
    snprintf((char *)t->team.teamName, 17, "TEAM %d", i);
    for (int32_t n = 0; n < 16; n++) {
        t->team.playerNumbers[n] = (uint8_t)(15 - n);
        snprintf((char *)t->players[n].playerName, 23, "PLAYER %d", n);
        t->players[n].price = (int8_t)(n + 1);
        t->players[n].form = (int8_t)(n - 8);
        t->players[n].shirtNumber = (int8_t)(n + 1);
    }
}

static void roundtrip(const ChallengeCupRun *r)
{
    ChallengeCupRun loaded;
    assert(ChallengeSave_Write((uint8_t *)"TEST.CHC", r) == 0);
    assert(file_size == 5534);
    assert(memcmp(file, "SWOSCHC\1", 8) == 0);
    /* Fixed wire bytes, independent of host struct layout / byte order. */
    assert(file[60] == 0x12 && file[61] == 0x34);
    memset(&loaded, 0xCC, sizeof loaded);
    assert(ChallengeSave_Read((uint8_t *)"TEST.CHC", &loaded) == 0);
    assert(memcmp(r, &loaded, sizeof loaded) == 0);
    assert(allocations == 0);
}

static void rejected(int32_t expected)
{
    ChallengeCupRun before, after;
    memset(&before, 0xA5, sizeof before); after = before;
    assert(ChallengeSave_Read((uint8_t *)"BAD.CHC", &after) == expected);
    assert(memcmp(&before, &after, sizeof before) == 0);
    assert(allocations == 0);
}

/* Re-sign deliberate semantic corruptions to exercise validation beyond checksum. */
static void resign(void)
{
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < file_size - 4; i++) hash = (hash ^ file[i]) * 16777619u;
    for (int32_t i = 0; i < 4; i++) file[file_size - 4 + i] = (uint8_t)(hash >> (24 - 8 * i));
}

int main(void)
{
    ChallengeCupRun run;
    int32_t cases = 0;
    for (world = WORLD_9697; world <= WORLD_2627; world++)
        for (int32_t cup = 0; cup < 2; cup++) {
            memset(&run, 0, sizeof run);
            run.cup = cup; run.bonus = world == WORLD_9697 && cup == 0;
            team(&run.underdog, 0);
            for (int32_t i = 0; i < 6; i++) team(&run.opponent[i], i + 1);
            int32_t last = 6 + run.bonus;
            for (int32_t r = 0; r <= last; r++) {
                run.round = r;
                if (r == 6 && run.bonus) {
                    run.bonusBuilt = 1;
                    team(&run.opponent[6], 7);
                }
                roundtrip(&run); cases++;
                if (r == last) break;
                run.out = 1;
                run.result[r] = RESULT_LOST;
                run.goals[r][1] = 2;
                roundtrip(&run); cases++;
                run.result[r] = RESULT_LEFT;
                roundtrip(&run); cases++;
                run.out = 0;
                run.result[r] = RESULT_WON;
                run.goals[r][1] = 0;
                run.skipped[r] = 1;
                run.round++;
                if (run.round == 6 && run.bonus) {
                    run.bonusBuilt = 1;
                    team(&run.opponent[6], 7);
                }
                roundtrip(&run); cases++;
                run.skipped[r] = 0;
                run.goals[r][0] = 0x0102; /* proves multibyte score encoding */
                run.goals[r][1] = 1;
            }
        }
    world = WORLD_2627;
    roundtrip(&run);
    assert(file[18] == 1 && file[19] == 2);
    fail_read = 1; rejected(1); fail_read = 0;
    fail_write = 1;
    assert(ChallengeSave_Write((uint8_t *)"TEST.CHC", &run) != 0);
    assert(allocations == 0); fail_write = 0;
    world = WORLD_9697; rejected(2); world = WORLD_2627;
    uint32_t size = file_size;
    for (uint32_t n = 0; n < size; n++) { file_size = n; rejected(1); }
    file_size = size;
    for (uint32_t i = 0; i < size; i++) { file[i] ^= 1; rejected(1); file[i] ^= 1; }
    const uint32_t offsets[] = {7, 9, 10, 11, 12, 13, 14, 16, 17, 118, 166};
    for (uint32_t i = 0; i < sizeof offsets / sizeof *offsets; i++) {
        roundtrip(&run);
        file[offsets[i]] = 0x7F; resign(); rejected(1);
    }
    /* A final won without a buildable bonus is also a complete, saveable cup. */
    world = WORLD_9697; run.cup = 0; roundtrip(&run);
    printf("Challenge saves: %d round trips; all truncations, byte corruptions, invalid states and I/O failures passed\n", cases);
    return 0;
}
