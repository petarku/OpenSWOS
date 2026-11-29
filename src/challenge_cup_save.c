/* .CHC v1: 16-byte header, seven 6-byte results, eight 684-byte team records,
 * then an FNV-1a checksum. Integers on disk are big-endian. Team records use
 * the game's fixed TEAM format (all bytes except globalTeamNumber), never a
 * dump of ChallengeCupRun or any pointers. Unrevealed bonus records are zero.
 * Squads are snapshots: loading does not redraw or depend on current pools. */
#include <string.h>
#include "challenge_cup_save.h"
#include "endian_helpers.h"
#include "swos_io.h"
#include "world.h"

enum { HEADER_BYTES = 16, RESULT_BYTES = 6, TEAM_BYTES = 684,
       FILE_BYTES = HEADER_BYTES + CHALLENGE_CUP_SLOTS * RESULT_BYTES +
                    (CHALLENGE_CUP_SLOTS + 1) * TEAM_BYTES + 4 };

static uint32_t checksum(const uint8_t *p, uint32_t n)
{
    uint32_t hash = 2166136261u;
    while (n--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

static int32_t valid_team(const TeamFileEx *t)
{
    uint32_t used = 0;
    if (!memchr(t->team.teamName, 0, sizeof t->team.teamName) ||
        !memchr(t->team.coachName, 0, sizeof t->team.coachName)) return 0;
    for (int32_t i = 0; i < 16; i++) {
        uint32_t n = t->team.playerNumbers[i];
        if (n >= 16 || (used & (1u << n)) ||
            !memchr(t->players[i].playerName, 0, sizeof t->players[i].playerName) ||
            t->players[i].price > 0x31) return 0;
        used |= 1u << n;
    }
    return 1;
}

static int32_t valid_run(const ChallengeCupRun *r)
{
    int32_t last = CHALLENGE_CUP_ROUNDS + r->bonus;
    if (r->cup < 0 || r->cup > 1 || r->bonus < 0 || r->bonus > 1 ||
        r->bonusBuilt < 0 || r->bonusBuilt > 1 || r->out < 0 || r->out > 1 ||
        r->round < 0 || r->round > last || (r->out && r->round == last) ||
        (r->bonus && (r->cup != 0 || World_Current() != WORLD_9697)) ||
        r->bonusBuilt != (r->bonus && r->round >= CHALLENGE_CUP_ROUNDS) ||
        !valid_team(&r->underdog)) return 0;
    for (int32_t i = 0; i < CHALLENGE_CUP_SLOTS; i++) {
        int32_t result = r->result[i];
        if (i < r->round) {
            if (result != RESULT_WON) return 0;
        } else if (i == r->round && r->out) {
            if (result != RESULT_LOST && result != RESULT_LEFT) return 0;
        } else if (result != RESULT_NONE || r->goals[i][0] || r->goals[i][1]) return 0;
        if (r->skipped[i] < 0 || r->skipped[i] > 1 ||
            (r->skipped[i] && (result != RESULT_WON || r->goals[i][0] || r->goals[i][1]))) return 0;
        if (i < CHALLENGE_CUP_ROUNDS || r->bonusBuilt) {
            const TeamFile *t = &r->opponent[i].team;
            if (!valid_team(&r->opponent[i])) return 0;
            if (i < CHALLENGE_CUP_ROUNDS) {
                if (t->countryNumber == r->underdog.team.countryNumber &&
                    t->teamOrdinal == r->underdog.team.teamOrdinal) return 0;
                for (int32_t j = 0; j < i; j++)
                    if (t->countryNumber == r->opponent[j].team.countryNumber &&
                        t->teamOrdinal == r->opponent[j].team.teamOrdinal) return 0;
            }
        }
    }
    return 1;
}

int32_t ChallengeSave_Write(const uint8_t *name, const ChallengeCupRun *r)
{
    if (!valid_run(r)) return 1;
    uint8_t *buf = swos_io_alloc(FILE_BYTES);
    if (!buf) return 1;
    memset(buf, 0, FILE_BYTES);
    memcpy(buf, "SWOSCHC", 7);
    buf[7] = 1;
    buf[8] = (uint8_t)World_Current();
    buf[9] = (uint8_t)r->cup;
    buf[10] = (uint8_t)r->bonus;
    buf[11] = (uint8_t)r->bonusBuilt;
    buf[12] = (uint8_t)r->round;
    buf[13] = (uint8_t)r->out;
    uint8_t *p = buf + HEADER_BYTES;
    for (int32_t i = 0; i < CHALLENGE_CUP_SLOTS; i++, p += RESULT_BYTES) {
        p[0] = (uint8_t)r->result[i];
        p[1] = (uint8_t)r->skipped[i];
        BE_WRITE_U16(p + 2, r->goals[i][0]);
        BE_WRITE_U16(p + 4, r->goals[i][1]);
    }
    for (int32_t i = 0; i <= CHALLENGE_CUP_SLOTS; i++, p += TEAM_BYTES) {
        const TeamFileEx *t = i == 0 ? &r->underdog : &r->opponent[i - 1];
        if (i == CHALLENGE_CUP_SLOTS && !r->bonusBuilt) continue;
        TeamFileEx disk = *t;
        disk.team.globalTeamNumber = (int16_t)HOST_TO_BE16((uint16_t)t->team.globalTeamNumber);
        memcpy(p, &disk, TEAM_BYTES);
    }
    BE_WRITE_U32(p, checksum(buf, FILE_BYTES - 4));
    int32_t result = swos_io_save(name, buf, FILE_BYTES);
    swos_io_free(buf);
    return result;
}

int32_t ChallengeSave_Read(const uint8_t *name, ChallengeCupRun *run)
{
    uint8_t *buf;
    uint32_t size;
    int32_t result = 1;
    if (swos_io_load_alloc(name, &buf, &size)) return 1;
    if (size != FILE_BYTES || memcmp(buf, "SWOSCHC", 7) || buf[7] != 1 ||
        buf[14] || buf[15] || BE_READ_U32(buf + size - 4) != checksum(buf, size - 4)) goto done;
    if (buf[8] != World_Current()) { result = 2; goto done; }
    /* Heap scratch: no half-loaded live run, and no large Amiga stack frame. */
    ChallengeCupRun *r = swos_io_alloc(sizeof *r);
    if (!r) goto done;
    memset(r, 0, sizeof *r);
    r->cup = buf[9]; r->bonus = buf[10]; r->bonusBuilt = buf[11];
    r->round = buf[12]; r->out = buf[13];
    const uint8_t *p = buf + HEADER_BYTES;
    for (int32_t i = 0; i < CHALLENGE_CUP_SLOTS; i++, p += RESULT_BYTES) {
        r->result[i] = (int8_t)p[0]; r->skipped[i] = (int8_t)p[1];
        r->goals[i][0] = BE_READ_U16(p + 2); r->goals[i][1] = BE_READ_U16(p + 4);
    }
    for (int32_t i = 0; i <= CHALLENGE_CUP_SLOTS; i++, p += TEAM_BYTES) {
        TeamFileEx *t = i == 0 ? &r->underdog : &r->opponent[i - 1];
        memcpy(t, p, TEAM_BYTES);
        t->team.globalTeamNumber = (int16_t)BE16_TO_HOST((uint16_t)t->team.globalTeamNumber);
    }
    if (valid_run(r)) { *run = *r; result = 0; }
    swos_io_free(r);
done:
    swos_io_free(buf);
    return result;
}
