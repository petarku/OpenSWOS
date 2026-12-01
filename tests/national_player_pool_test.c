/* Host-side checks of nationality filtering, ordering and squad identities. */
#include <assert.h>
#include "../src/national_player_pool.c"

uint8_t _nationalTeamNationality = 37;
uint16_t _careerUnavailablePlayerList[8];
uint16_t _careerUnavailablePlayerLookupTable[40];
/* The game's value tables, as a ramp: band = price, value = band * 100 (thousands). */
uint8_t _avgTeamValues[128];
uint16_t _avgTeamValueBases[128];
void *_playerPositionsStringTable[8];
void FormatPlayerPriceText(uint16_t price, uint8_t *dst) { (void)price; dst[0] = 0; }

/* The screen's game hooks: unused by these checks, stubbed so the PE link resolves them. */
uint16_t _careerAddIntlPlayerResult, _careerNumPlayers, _selTeamNumber;
TeamFileEx _careerTeam;
MenuEntry _menuEntries[64];
PlayerFile *SquadExtras_BenchPlayer(uint16_t t, int32_t i, uint16_t *s) { (void)t; (void)i; (void)s; return NULL; }
void DrawMenu(void) {}
void ShowMenu(uint8_t *m) { (void)m; }
void ShowErrorMenu(uint8_t *t) { (void)t; }
void SetExitMenuFlag(void) {}
void Career_RemoveInternationalPlayersByMask(uint32_t m) { (void)m; }
void Career_AddInternationalPlayerPicked(uint16_t t, uint16_t s) { (void)t; (void)s; }
int32_t Career_ForEachClub(int32_t (*each)(const TeamFileEx *, void *), void *c) { (void)each; (void)c; return 0; }

int main(void)
{
    for (int32_t i = 0; i < 128; i++) {
        _avgTeamValues[i] = (uint8_t)i;
        _avgTeamValueBases[i] = (uint16_t)(i * 100);
    }
    TeamFileEx club = {0};
    club.team.countryNumber = 8; /* Foreign club: nationality, not league, governs eligibility. */
    club.team.teamOrdinal = 2;
    club.team.globalTeamNumber = 123;
    memcpy(club.team.teamName, "FOREIGN CLUB", 12);
    PlayerFile p = {0};
    p.nationality = 37;
    memcpy(p.playerName, "STRIKER", 8);
    p.positionAndFace = 7 << 5;
    p.price = 40;
    collect(&club, &p, 0);
    p.nationality = 1;
    collect(&club, &p, 1);
    assert(s_count == 1);
    p.nationality = 37;
    p.playerName[0] = (int8_t)0xFF;
    collect(&club, &p, 2);
    assert(s_count == 1);
    memcpy(p.playerName, "KEEPER", 7);
    p.positionAndFace = 0;
    p.price = 30;
    collect(&club, &p, 16); /* Extra squad players retain their actual source slot. */
    qsort(s_players, s_count, sizeof *s_players, compare);
    assert(s_players[0].slot == 0 && s_players[1].slot == 16);
    s_position = 1;
    qsort(s_players, s_count, sizeof *s_players, compare);
    assert(s_players[0].slot == 16 && s_players[1].slot == 0);
    for (int32_t i = 0; i < 40; i++) _careerUnavailablePlayerLookupTable[i] = 0xFFFF;
    _careerUnavailablePlayerLookupTable[6] = 0x0802;
    _careerUnavailablePlayerLookupTable[7] = 16;
    assert(squad_slot(&s_players[0]) == 3);
    assert(squad_slot(&s_players[1]) == -1);
    _careerUnavailablePlayerList[0] = 123;
    _careerUnavailablePlayerList[1] = 0;
    assert(unavailable(&s_players[1]));
    assert(!unavailable(&s_players[0]));
    free(s_players);
    puts("national player pool: OK");
    return 0;
}
