/* One national call-up list, across domestic and foreign clubs, on both targets.
 * The snapshot lives in memory until a match day (build() below); saves keep the normal
 * squad state and never this list. */
#include "national_player_pool.h"
#include "menu_data.h"
#include "menu_system.h"
#include "squad_extras.h"
#include "mod_api.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

extern int32_t Career_ForEachClub(int32_t (*each)(const TeamFileEx *, void *), void *);
extern void Career_AddInternationalPlayerPicked(uint16_t team, uint16_t slot);
extern void Career_RemoveInternationalPlayersByMask(uint32_t mask);
extern void SetExitMenuFlag(void);
extern void ShowErrorMenu(uint8_t *text);
extern uint8_t _nationalTeamNationality;
extern uint16_t _careerUnavailablePlayerList[], _careerUnavailablePlayerLookupTable[];
extern uint16_t _careerAddIntlPlayerResult, _careerNumPlayers;
extern TeamFileEx _careerTeam;
extern MenuEntry _menuEntries[];

typedef struct {
    uint16_t team, global, slot;
    uint8_t position;
    int32_t value;
    char name[24], club[18];
} Candidate;

enum { ROWS = 12, FIRST = 3, PREV = FIRST + ROWS, NEXT, BACK, STATUS, ENTRIES };
static Candidate *s_players;
static int32_t s_count, s_capacity, s_failed, s_top, s_position;
static char s_title[64], s_rows[ROWS][80], s_status[80];

/* Packed menu commands, the same native-pointer layout as menu_data.c. */
#pragma pack(push, 1)
typedef struct {
    MenuCoords16 coords;
    MenuCmd_Nav nav;
    MenuCmd_Colors colors;
    MenuCmd_TextPtr text;
    MenuCmd_OnSelect select;
    uint16_t end;
} PoolEntry;
typedef struct {
    MenuHeader header;
    MenuMark wide;
    PoolEntry entry[ENTRIES];
    MenuMark end;
} PoolMenu;
#pragma pack(pop)
static PoolMenu s_menu;

static void copy_name(char *out, const int8_t *in, int32_t max)
{
    int32_t n = 0;
    while (n < max && in[n]) { out[n] = (char)in[n]; n++; }
    out[n] = 0;
}

static void collect(const TeamFileEx *club, const PlayerFile *p, uint16_t slot)
{
    if (s_failed || p->nationality != (int8_t)_nationalTeamNationality ||
        !p->playerName[0] || (uint8_t)p->playerName[0] == 0xFF)
        return;
    if (s_count == s_capacity) {
        int32_t capacity = s_capacity + 128;
        Candidate *next = realloc(s_players, (uint32_t)capacity * sizeof *next);
        if (!next) { s_failed = 1; return; }
        s_players = next;
        s_capacity = capacity;
    }
    Candidate *c = &s_players[s_count++];
    c->team = PACK_BE_U16(club->team.countryNumber, club->team.teamOrdinal);
    c->global = club->team.globalTeamNumber;
    c->slot = slot;
    c->position = (p->positionAndFace & PF_POSITION_MASK) >> PF_POSITION_SHIFT;
    c->value = ModApi_PlayerValue(p);
    copy_name(c->name, p->playerName, 23);
    copy_name(c->club, club->team.teamName, 17);
}

static int32_t visit(const TeamFileEx *club, void *ctx)
{
    (void)ctx;
    for (uint16_t i = 0; i < 16; i++) collect(club, &club->players[i], i);
    const uint16_t team = PACK_BE_U16(club->team.countryNumber, club->team.teamOrdinal);
    for (int32_t i = 0; i < SQX_MAX; i++) {
        uint16_t slot;
        const PlayerFile *p = SquadExtras_BenchPlayer(team, i, &slot);
        if (!p) break;
        collect(club, p, slot);
    }
    return s_failed;
}

static int compare(const void *av, const void *bv)
{
    const Candidate *a = av, *b = bv;
    if (s_position && a->position != b->position)
        return (int)a->position - b->position;
    if (a->value != b->value) return a->value > b->value ? -1 : 1;
    int32_t name = strcmp(a->name, b->name);
    if (name) return name;
    if (a->team != b->team) return a->team < b->team ? -1 : 1;
    return (int)a->slot - b->slot;
}

static int32_t squad_slot(const Candidate *c)
{
    for (int32_t i = 0; i < 20; i++)
        if (_careerUnavailablePlayerLookupTable[2*i] == c->team &&
            _careerUnavailablePlayerLookupTable[2*i+1] == c->slot) return i;
    return -1;
}

static int32_t unavailable(const Candidate *c)
{
    for (int32_t i = 0; i < 4; i++)
        if (_careerUnavailablePlayerList[2*i] == c->global &&
            _careerUnavailablePlayerList[2*i+1] == c->slot) return 1;
    return 0;
}

static void refresh(void)
{
    static const char *positions[] = { "GK", "RB", "LB", "CD", "RW", "LW", "MF", "ST" };
    char country[18];
    copy_name(country, _careerTeam.team.teamName, 17);
    snprintf(s_title, sizeof s_title, "%s - ALL PLAYERS", country);
    _menuEntries[0].fg = (uintptr_t)s_title;
    _menuEntries[1].fg = (uintptr_t)(s_position ? "SORT: POSITION" : "SORT: VALUE (HIGH FIRST)");
    for (int32_t i = 0; i < ROWS; i++) {
        MenuEntry *e = &_menuEntries[FIRST+i];
        e->isInvisible = s_top+i >= s_count;
        if (e->isInvisible) continue;
        const Candidate *c = &s_players[s_top+i];
        int32_t picked = squad_slot(c) >= 0, injured = unavailable(c);
        snprintf(s_rows[i], sizeof s_rows[i], "%c %-20.20s %-2s %5uK %-16.16s",
                 picked ? '+' : injured ? '!' : ' ', c->name, positions[c->position],
                 (unsigned)(c->value < 0 ? 0 : c->value), c->club);
        e->fg = (uintptr_t)s_rows[i];
        e->bgColor = picked ? 11 : injured ? 9 : 13;
        e->isDisabled = injured && !picked;
        e->upEntry = i ? FIRST+i-1 : 1;
        e->downEntry = i+1 < ROWS && s_top+i+1 < s_count ? FIRST+i+1 : BACK;
    }
    _menuEntries[PREV].isDisabled = s_top == 0;
    _menuEntries[NEXT].isDisabled = s_top+ROWS >= s_count;
    snprintf(s_status, sizeof s_status, "%u/20 IN SQUAD   %u-%u OF %u   + SELECTED  ! UNAVAILABLE",
             (unsigned)_careerNumPlayers, (unsigned)(s_count ? s_top+1 : 0),
             (unsigned)(s_top+ROWS < s_count ? s_top+ROWS : s_count), (unsigned)s_count);
    _menuEntries[STATUS].fg = (uintptr_t)s_status;
}

static void choose(MenuEntry *e)
{
    int32_t index = s_top + e->ordinal-FIRST;
    if (index < 0 || index >= s_count) return;
    const Candidate *c = &s_players[index];
    int32_t slot = squad_slot(c);
    if (slot >= 0) {
        Career_RemoveInternationalPlayersByMask((uint32_t)1 << slot);
    } else if (!unavailable(c)) {
        Career_AddInternationalPlayerPicked(c->team, c->slot);
        if (_careerAddIntlPlayerResult == 1) {
            SetExitMenuFlag(); /* Existing squad screen handles replacement. */
            return;
        }
    }
    refresh();
    DrawMenu();
}

static void sort(void)
{
    s_position ^= 1;
    qsort(s_players, (uint32_t)s_count, sizeof *s_players, compare);
    s_top = 0;
    refresh(); DrawMenu();
}
static void previous(void) { if (s_top >= ROWS) s_top -= ROWS; refresh(); DrawMenu(); }
static void next(void) { if (s_top+ROWS < s_count) s_top += ROWS; refresh(); DrawMenu(); }

static void entry(int32_t n, int16_t x, int16_t y, int16_t w, int16_t h,
                  char *text, void *action, int8_t up, int8_t down)
{
    PoolEntry *e = &s_menu.entry[n];
    e->coords = (MenuCoords16){ x,y,w,h };
    e->nav = (MenuCmd_Nav){ MENU_CMD_NAV,-1,-1,up,down };
    e->colors = (MenuCmd_Colors){ MENU_CMD_COLORS, action ? 13 : 7 };
    e->text = (MenuCmd_TextPtr){ MENU_CMD_TEXT_PTR, n >= FIRST && n < PREV ? 0x8000 : 0, text };
    e->select = (MenuCmd_OnSelect){ MENU_CMD_ONSELECT_FIRE, action };
    e->end = MENU_CMD_END;
}

/* The list is kept between opens: building it unpacks every country's team file (about 28 s on
 * the Amiga). A played match day, a new career or a loaded one drops it, since clubs' squads may
 * have changed; the nationality and the national team are checked too. */
static uint32_t s_generation = 1, s_builtGeneration;
static uint8_t s_builtNationality;
static uint16_t s_builtTeam;

void NationalPlayerPool_Invalidate(void)
{
    s_generation++;
}

static int32_t build(void)
{
    extern uint16_t _selTeamNumber;
    if (s_players && s_builtGeneration == s_generation &&
        s_builtNationality == _nationalTeamNationality && s_builtTeam == _selTeamNumber)
        return 1;
    free(s_players);
    s_players = NULL;
    s_count = s_capacity = s_failed = s_position = 0;
    if (Career_ForEachClub(visit, NULL) < 0 || s_failed) {
        free(s_players); s_players = NULL;
        return 0;
    }
    qsort(s_players, (uint32_t)s_count, sizeof *s_players, compare);
    s_builtGeneration = s_generation;
    s_builtNationality = _nationalTeamNationality;
    s_builtTeam = _selTeamNumber;
    return 1;
}

void NationalPlayerPool_Show(void)
{
    s_top = 0;
    _careerAddIntlPlayerResult = 0xFFFF;
    if (!build()) {
        ShowErrorMenu((uint8_t *)"NOT ENOUGH MEMORY FOR PLAYER LIST");
        return;
    }
    s_menu.header = (MenuHeader){ refresh, refresh, NULL, 1 };
    s_menu.wide = MENU_MARK_WIDE_COORDS;
    s_menu.end = MENU_MARK_END_MENU;
    entry(0, 2,0,300,15,s_title,NULL,-1,-1);
    entry(1, 52,19,200,11,"",sort,-1,s_count ? FIRST : BACK);
    entry(2, 2,33,300,9,"PLAYER                POS VALUE   CLUB",NULL,-1,-1);
    for (int32_t i = 0; i < ROWS; i++)
        entry(FIRST+i,2,44+i*12,300,11,s_rows[i],choose,1,BACK);
    entry(PREV,2,190,85,12,"PREVIOUS",previous,FIRST,BACK);
    entry(NEXT,217,190,85,12,"NEXT",next,FIRST,BACK);
    entry(BACK,102,190,100,12,"SQUAD / BACK",SetExitMenuFlag,FIRST,-1);
    s_menu.entry[BACK].nav.left = PREV; s_menu.entry[BACK].nav.right = NEXT;
    s_menu.entry[PREV].nav.right = BACK; s_menu.entry[NEXT].nav.left = BACK;
    entry(STATUS,2,208,300,9,s_status,NULL,-1,-1);
    ShowMenu((uint8_t *)&s_menu);
}
