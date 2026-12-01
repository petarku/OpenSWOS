/* Challenge Cup: choose a club or nation in the active world, then play six
 * random opponents from its precomputed strength groups. See docs/CHALLENGE_CUP.md. */
#include <string.h>
#ifdef SWOS_SDL_BUILD
#include <stdio.h>
#include <time.h>
#endif

#include "challenge_cup.h"
#include "challenge_cup_save.h"
#include "challenge_groups.h"
#include "world.h"
#include "display.h"
#include "game_types.h"
#include "menu_system.h"
#include "menus.h"
#include "play_match_menu.h"    /* TEAM_COMPUTER, TEAM_PLAYER_COACH */
#include "sprites.h"
#include "string_utils.h"
#include "swos_io.h"
#include "team_stars.h"
#include "ghost_teams.h"
#include "united_ui.h"          /* United_DrawLock: a later round's padlock */

extern uint8_t  _specialsMenu[];
extern uint8_t *_spriteGraphicsPtr;
extern uint8_t  _teamFileBuffer[];
extern uint8_t  _gameName[], _gameRound[];
extern TeamFileEx _selectedTeams[];
extern uint16_t _numSelectedTeams;
extern uint16_t _gameType, _contestStarted;
extern uint8_t _saveFileTitle[];
extern uint16_t _teamsLoaded;
extern uint16_t _pitchType, _pitchTypeOrSeason, _friendlyPitchType, _friendlySeason;
extern uint16_t _minSubstitutes, _maxSubstitutes;
extern int16_t  _extraTimeState, _penaltiesState;
extern uint16_t _quitToDos, _fadeInitFlag;
extern volatile uint16_t _fadeState;
extern int16_t  LoadTeamFile(uint16_t extNumber);
extern void     InitTeams(void);
extern void     PlayFriendly(void);
extern volatile uint16_t _currentTick;
extern void     ShowErrorMenu(uint8_t *text);

enum {
    kNameBytes  = 17,
    kRows       = 14,               /* _specialsMenu's entries */
    kSeasonal   = 0xFFFE,           /* _pitchType: SEASONAL */
    kRandomPitch = 0xFFFF,
    kSeasonSep  = 7,
};
/* Keep the original round schedule for now; choosing a stronger player team
 * never raises these targets. The nine underlying pools are independent of it. */
enum { CUP_CLUB, CUP_NATIONAL, kCups };
static const uint8_t k_roundLow[kCups][CHALLENGE_CUP_ROUNDS] = {
    { 1, 4, 5, 6, 7, 8 }, { 1, 3, 4, 5, 6, 8 }
};
static const uint8_t k_roundHigh[kCups][CHALLENGE_CUP_ROUNDS] = {
    { 1, 4, 5, 6, 7, 9 }, { 1, 3, 4, 5, 7, 9 }
};
static const char *const k_titles[kCups] = { "CHALLENGE CUP", "NATIONAL CHALLENGE CUP" };
static TeamFileEx s_selected;
static int32_t s_selectedValid, s_kind, s_rating = 1;

/* The six rounds, then the BONUS MATCH after the final: a cup with a bonus team (CHALLENGE
 * CUP's BEST XI, ghost_teams.c) offers it to the side that has won the cup. It is a surprise:
 * the ladder shows "???" until the final is won, and only then is the team built -- a dozen
 * team files to load, which on the Amiga is a wait nobody should have at every start for a
 * match most runs never reach. */
enum { BONUS = CHALLENGE_CUP_ROUNDS, kSlots = CHALLENGE_CUP_ROUNDS + 1 };
static const char *const k_roundNames[kSlots] = {
    "FIRST ROUND", "SECOND ROUND", "LAST 16", "QUARTER-FINAL", "SEMI-FINAL", "FINAL",
    "BONUS MATCH",
};

/* ---- the run ---- */

static ChallengeCupRun s_run;

/* The match: armed by play_round around its InitAndPlayGame, latched at kick-off. */
static int32_t  s_armed;            /* the next match is a challenge cup round */
static int32_t  s_match;            /* this match is one (latched) */
static int32_t  s_winner;           /* 1, 2, 0 = drawn; -1 = no final whistle yet */
static uint16_t s_goals[2];

/* ---- teams ---- */

/* The draw has a generator of its own. The match RNG is seeded once per PRESET COMPETITION
 * from the ticks since start-up, so two games started alike drew the same six; this one
 * takes the clock at each draw (the moment CHALLENGE CUP or NEW DRAW is pressed) and keeps
 * its state between draws. It leaves the match RNG alone. */
static uint32_t s_rng;

static void seed_draw(void)
{
    s_rng = s_rng * 1103515245u + 12345u;
    s_rng ^= (uint32_t)_currentTick << 16 | _currentTick;
#ifdef SWOS_SDL_BUILD
    s_rng ^= (uint32_t)time(NULL);
#endif
    if (s_rng == 0)
        s_rng = 0x2545F491u;
}

static uint32_t draw_random(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

/* A team's name as a C string: the file's 17 bytes, NUL-terminated, trailing spaces off.
 * (swos_io_snprintf has no "%.17s".) */
static const char *team_name(const TeamFileEx *team, char out[kNameBytes + 1])
{
    int32_t n = 0;
    while (n < kNameBytes && team->team.teamName[n])
        n++;
    memcpy(out, team->team.teamName, (uint32_t)n);
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = 0;
    return out;
}

static TeamFileEx *team_file(uint16_t *count)
{
    *count = *(uint16_t *)_teamFileBuffer;  /* host order once loaded (LoadTeamFile) */
    return (TeamFileEx *)(_teamFileBuffer + 2);
}

static uint16_t team_id(const TeamFileEx *team)
{
    return (uint16_t)((team->team.countryNumber << 8) | team->team.teamOrdinal);
}

static int32_t load_team(uint16_t id, int32_t group, TeamFileEx *out)
{
    if (LoadTeamFile(id >> 8) != 0)
        return 0;
    uint16_t count;
    const TeamFileEx *records = team_file(&count);
    for (uint16_t i = 0; i < count; i++)
        if (records[i].team.teamOrdinal == (uint8_t)id) {
            int32_t rating = TeamStars_HalfStars(&records[i]);
            if (rating > 9) rating = 9;
            if (rating != group) return 0;  /* changed data: regenerate the pools */
            *out = records[i];
            return 1;
        }
    return 0;
}

static void choose_team(void)
{
    extern uint16_t _chooseTeamsResult, _choosingPreset;
    const uint16_t preset = _choosingPreset;
    _choosingPreset = 0;
    _chooseTeamsResult = 0;
    GoGetTeamsForPlay((uint8_t *)"CHALLENGE CUP", (uint8_t *)"USE TEAM", 1,
                     s_kind == CUP_CLUB, s_kind == CUP_NATIONAL, 0);
    _choosingPreset = preset;
    if (_chooseTeamsResult && _numSelectedTeams == 1) {
        s_selected = _selectedTeams[0];
        s_selectedValid = 1;
    }
}

static void random_team(void)
{
    const ChallengeGroups *groups = ChallengeGroups_Current();
    uint16_t id;
    int32_t group;
    seed_draw();
    if (!groups) {
        ShowErrorMenu((uint8_t *)"NO CHALLENGE GROUPS FOR THIS WORLD");
        return;
    }
    if (groups->offsets[s_kind][s_rating] == groups->offsets[s_kind][s_rating - 1]) {
        ShowErrorMenu((uint8_t *)"NO TEAMS AT THIS STAR RATING");
        return;
    }
    _teamsLoaded = 0;
    if (ChallengeGroups_Pick(groups, s_kind, s_rating, s_rating, s_rating, 0, 0,
                             draw_random(), &id, &group) &&
        load_team(id, group, &s_selected))
        s_selectedValid = 1;
    else
        ShowErrorMenu((uint8_t *)"CHALLENGE GROUPS NEED UPDATING");
    _teamsLoaded = 0;
}

static int32_t new_run(int32_t which)
{
    const ChallengeGroups *groups = ChallengeGroups_Current();
    uint16_t used[CHALLENGE_CUP_ROUNDS + 1];
    int32_t minGroup = 1;
    if (!groups) {
        ShowErrorMenu((uint8_t *)"NO CHALLENGE GROUPS FOR THIS WORLD");
        return 0;
    }
    ChallengeCupRun *run = swos_io_alloc(sizeof *run);
    if (!run) {
        ShowErrorMenu((uint8_t *)"NOT ENOUGH MEMORY FOR CHALLENGE CUP");
        return 0;
    }
    memset(run, 0, sizeof *run);
    run->cup = which;
    run->underdog = s_selected;
    used[0] = team_id(&s_selected);
    seed_draw();
    _teamsLoaded = 0;
    for (int32_t round = 0; round < CHALLENGE_CUP_ROUNDS; round++) {
        int32_t group;
        if (!ChallengeGroups_Pick(groups, which, k_roundLow[which][round],
                k_roundHigh[which][round], minGroup, used, round + 1, draw_random(),
                &used[round + 1], &group) ||
            !load_team(used[round + 1], group, &run->opponent[round])) {
            _teamsLoaded = 0;
            swos_io_free(run);
            ShowErrorMenu((uint8_t *)"CHALLENGE GROUPS NEED UPDATING");
            return 0;
        }
        minGroup = group;
    }
    _teamsLoaded = 0;
    /* The imported bonus references 96/97 players; other worlds have no such team. */
    run->bonus = which == CUP_CLUB && World_Current() == WORLD_9697;
    s_run = *run;
    swos_io_free(run);
    InitCareerVariables(GAME_TYPE_CHALLENGE_CUP);
    StringCopy((uint8_t *)"SAVE CHALLENGE CUP", _saveFileTitle);
    return 1;
}

int16_t ChallengeCup_Save(uint8_t *filename)
{
    if (ChallengeSave_Write(filename, &s_run)) {
        ShowErrorMenu((uint8_t *)"COULD NOT SAVE CHALLENGE CUP");
        return 1;
    }
    return 0;
}

int16_t ChallengeCup_Load(uint8_t *filename)
{
    int32_t result = ChallengeSave_Read(filename, &s_run);
    if (result) {
        ShowErrorMenu((uint8_t *)(result == 2 ? "SAVE IS FROM ANOTHER WORLD"
                                             : "INVALID CHALLENGE CUP SAVE"));
        return 1;
    }
    InitCareerVariables(GAME_TYPE_CHALLENGE_CUP);
    StringCopy((uint8_t *)"SAVE CHALLENGE CUP", _saveFileTitle);
    s_selected = s_run.underdog;
    _contestStarted = 1;
    s_selectedValid = 1;
    s_kind = s_run.cup;
    s_armed = s_match = 0;
    return 0;
}

/* ---- a round ---- */

static void restore_menus(void)
{
    CommonMenuExit();
    _fadeState = 0;
    _fadeInitFlag = 0x03E7u;
    ResetMenuViewState();
    PrepareMenuForFadeIn();
}

/* The final is won: build the bonus match's team (the surprise). One not in this database
 * (logged) means no bonus match, and the cup ends won. */
static void reveal_bonus(void)
{
    const GhostTeam *ghost = &g_ghostBestXI;

    if (!s_run.bonus || s_run.bonusBuilt)
        return;
    s_run.bonusBuilt = GhostTeams_Build(ghost, 0, &s_run.opponent[BONUS]);
    s_run.bonus = s_run.bonusBuilt;
    if (s_run.bonusBuilt)
        s_run.opponent[BONUS].team.teamControls = TEAM_COMPUTER;
#ifdef SWOS_SDL_BUILD
    if (s_run.bonusBuilt)
        fprintf(stderr, "[challenge-cup] bonus match: %s (%d)\n", ghost->name,
                (int)TeamStars_HalfStars(&s_run.opponent[BONUS]));
#endif
}

#ifdef SWOS_TEST_RULES
/* SKIP ROUND, tester builds only (SWOS_TEST_RULES, never a release): the round counts as won,
 * unplayed, so the later rounds and the bonus match -- its reveal too -- can be checked
 * without playing the cup through. */
static void skip_round(void)
{
    s_run.result[s_run.round] = RESULT_WON;
    s_run.skipped[s_run.round] = 1;
#ifdef SWOS_SDL_BUILD
    fprintf(stderr, "[challenge-cup] %s skipped (tester build)\n", k_roundNames[s_run.round]);
#endif
    if (++s_run.round == BONUS)
        reveal_bonus();
    _contestStarted = 0;
}
#endif

/* The round's match, set up as the friendly's selection would set it up (ShowFriendlyMenu,
 * ChooseTeamsMenu) with the underdog as the player's team and the opponent the computer's. */
static void play_round(void)
{
    int32_t round = s_run.round;
    /* Challenge Cup is a competition in the menus; each tie still uses the
     * friendly match path, including its pre-match and post-match screens. */
    _gameType = 0;

    _pitchTypeOrSeason = 0;
    _friendlyPitchType = _pitchType != kSeasonal ? _pitchType : kRandomPitch;
    _friendlySeason = kSeasonSep;
    _minSubstitutes = 2;
    _maxSubstitutes = 5;
    _selectedTeams[0] = s_run.underdog;
    _selectedTeams[0].team.teamControls = TEAM_PLAYER_COACH;
    _selectedTeams[1] = s_run.opponent[round];
    _selectedTeams[1].team.teamControls = TEAM_COMPUTER;
    _numSelectedTeams = 2;
    InitTeams();

    s_armed = 1;
    s_match = 0;
    s_winner = -1;
    PlayFriendly();
    _gameType = GAME_TYPE_CHALLENGE_CUP;
    s_armed = 0;

    if (s_match) {                  /* kicked off: the round is played */
        _contestStarted = 0;
        s_run.goals[round][0] = s_goals[0];
        s_run.goals[round][1] = s_goals[1];
        if (s_winner == 1) {
            s_run.result[round] = RESULT_WON;
            s_run.round++;
            if (s_run.round == BONUS)
                reveal_bonus();
        } else {                    /* lost, or left before the final whistle */
            s_run.result[round] = s_winner < 0 ? RESULT_LEFT : RESULT_LOST;
            s_run.out = 1;
        }
#ifdef SWOS_SDL_BUILD
        char name[kNameBytes + 1];
        fprintf(stderr, "[challenge-cup] %s v %s: %u-%u, %s\n", k_roundNames[round],
                team_name(&s_run.opponent[round], name), (unsigned)s_goals[0],
                (unsigned)s_goals[1], s_winner == 1 ? "through" : s_winner < 0 ? "left" : "out");
#endif
    }
    s_match = 0;
    _teamsLoaded = 0;
    restore_menus();
}

void ChallengeCup_TakeMatchRules(void)
{
    if (!s_armed)
        return;
    StringCopy((uint8_t *)k_titles[s_run.cup], _gameName);
    StringCopy((uint8_t *)k_roundNames[s_run.round], _gameRound);
    _extraTimeState = 1;
    _penaltiesState = 1;
}

void ChallengeCup_BeginMatch(void)
{
    s_match = s_armed;
    s_winner = -1;
    s_goals[0] = s_goals[1] = 0;
}

void ChallengeCup_FinalWhistle(uint16_t goals1, uint16_t goals2, int32_t winner)
{
    if (!s_match)
        return;
    s_goals[0] = goals1;
    s_goals[1] = goals2;
    s_winner = winner;
}

int32_t ChallengeCup_InMatch(void)
{
    return s_match;
}

/* ---- the screens: _specialsMenu ---- */

enum { SCREEN_SPECIALS, SCREEN_RATING, SCREEN_CONFIRM, SCREEN_CUP };
enum { ACT_NONE, ACT_EXIT, ACT_PLAY, ACT_NEW, ACT_SKIP, ACT_CHOOSE,
       ACT_CHOOSE_NATIONAL, ACT_RANDOM_CLUB, ACT_RANDOM_NATIONAL, ACT_RANDOM,
       ACT_START, ACT_RATING_FIRST = 100 };
enum {
    ROW_HEADER = 0, ROW_TEAM = 1, ROW_FIRST_ROUND = 2,          /* 2..7: the rounds */
    ROW_STATUS = 8, ROW_PLAY = 9, ROW_EXIT = 11, ROW_BONUS = 12, ROW_SKIP = 13,
    ROW_SPECIAL_FIRST = 2,          /* SPECIALS: each cup's button, its line under it */
    ROW_SPECIAL_RULES = 8,
};
enum {                              /* menu palette (docs/LOCAL_WORKFLOW.md) */
    COL_NONE = 0, COL_ORANGE = 6, COL_GRAY = 7, COL_RED = 10, COL_BLUE = 13, COL_GREEN = 14,
    COL_EXIT = 12, COL_HEADER = 0x17,
};

static int32_t s_screen, s_action, s_actions[kRows], s_randomSelection;
static int32_t s_requested;
static char    s_text[kRows][64];

static void row(int32_t n, int32_t y, const char *label, int32_t action, int32_t color)
{
    MenuEntry *e = CalcMenuEntryAddress((uint16_t)n);
    swos_io_snprintf(s_text[n], sizeof s_text[n], "%s", label);
    e->fg = (uintptr_t)s_text[n];
    e->x = 8; e->y = (uint16_t)y;
    e->dwWidth = 304; e->dwHeight = 14;
    e->isInvisible = 0;
    e->isDisabled = action == ACT_NONE;
    e->bgColor = (uint16_t)color;
    s_actions[n] = action;
}

/* The team a row shows the stars of: the underdog, or a round's opponent. */
static const TeamFileEx *row_team(uint16_t ordinal)
{
    if (ordinal == ROW_TEAM)
        return s_screen == SCREEN_CUP ? &s_run.underdog : s_selectedValid ? &s_selected : 0;
    if (ordinal >= ROW_FIRST_ROUND && ordinal < ROW_FIRST_ROUND + CHALLENGE_CUP_ROUNDS)
        return &s_run.opponent[ordinal - ROW_FIRST_ROUND];
    if (ordinal == ROW_BONUS && s_run.bonusBuilt)
        return &s_run.opponent[BONUS];      /* no stars while it is a surprise */
    return 0;
}

/* A round not reached yet (gray): the CHALLENGES' padlock before its name, in the room kLockPad
 * leaves at the front of the centred label (the user, 2026-12-01). */
#define kLockPad "   "
static void draw_lock(const MenuEntry *e)
{
    extern void *_charTables[];
    extern uint16_t GetTextWidth(uint8_t *text, uint8_t *charsTable);
    uint8_t *ct = (uint8_t *)_charTables[((e->stringFlags & STR_FLAGS_MASK) >> 2) / 4];
    if (!ct || !e->fg)
        return;
    const int32_t start = e->x + ((int32_t)e->dwWidth - GetTextWidth((uint8_t *)e->fg, ct)) / 2;
    United_DrawLock(start + GetTextWidth((uint8_t *)kLockPad, ct) - 11, e->y + ((int32_t)e->dwHeight - 8) / 2);
}

/* The squad screen's value stars at the row's right end. */
static void draw_row_stars(MenuEntry *e)
{
    const TeamFileEx *team = row_team(e->ordinal);
    SpriteGraphics *spr;
    int32_t frame;

    if (e->ordinal >= ROW_FIRST_ROUND && e->bgColor == COL_GRAY)
        draw_lock(e);
    if (!team)
        return;
    frame = TEAM_STARS_FIRST_FRAME + TeamStars_HalfStars(team) - 1;
    spr = ((SpriteGraphics **)_spriteGraphicsPtr)[frame];
    DrawSprite16Pixels((uint16_t)frame, (int16_t)(e->x + e->dwWidth - 4 - spr->pixWidth),
                       (int16_t)(e->y + (e->dwHeight - spr->nlines) / 2));
}

/* How round r went, for the status line: "WON 2-1", "1-1, WON ON PENALTIES", ... */
static void round_result(int32_t r, char *buf, uint32_t cap)
{
    uint16_t g1 = s_run.goals[r][0], g2 = s_run.goals[r][1];

    if (s_run.skipped[r])
        swos_io_snprintf(buf, cap, "%s SKIPPED", k_roundNames[r]);
    else if (s_run.result[r] == RESULT_LEFT)
        swos_io_snprintf(buf, cap, "MATCH LEFT");
    else if (g1 == g2)
        swos_io_snprintf(buf, cap, "%u-%u, %s ON PENALTIES", (unsigned)g1, (unsigned)g2,
                         s_run.result[r] == RESULT_WON ? "WON" : "LOST");
    else
        swos_io_snprintf(buf, cap, "%s %u-%u", s_run.result[r] == RESULT_WON ? "WON" : "LOST",
                         (unsigned)g1, (unsigned)g2);
}

static void cup_screen(void)
{
    char buf[64], how[40], name[kNameBytes + 1];
    int32_t last = CHALLENGE_CUP_ROUNDS + s_run.bonus;          /* the rounds there are */
    int32_t finished = s_run.out || s_run.round == last;
    int32_t champions = s_run.round >= CHALLENGE_CUP_ROUNDS;
    int32_t i;

    row(ROW_HEADER, 0, k_titles[s_run.cup], ACT_NONE, COL_HEADER);
    row(ROW_TEAM, 20, team_name(&s_run.underdog, name), ACT_NONE, COL_NONE);
    CalcMenuEntryAddress(ROW_TEAM)->afterDrawCb = draw_row_stars;
    for (i = 0; i < last; i++) {
        int32_t n = i < CHALLENGE_CUP_ROUNDS ? ROW_FIRST_ROUND + i : ROW_BONUS;
        int32_t color = s_run.result[i] == RESULT_WON  ? COL_GREEN
                      : s_run.result[i] != RESULT_NONE ? COL_RED
                      : i == s_run.round && !s_run.out ? COL_BLUE     /* (the round to play: blue, the user) */
                      : COL_GRAY;                   /* (a later round: not to be skipped to) */
        swos_io_snprintf(buf, sizeof buf, "%s%s: %s", color == COL_GRAY ? kLockPad : "", k_roundNames[i],
                         i == BONUS && !s_run.bonusBuilt ? "???"
                                                         : team_name(&s_run.opponent[i], name));
        row(n, 38 + 16 * i, buf, ACT_NONE, color);
        CalcMenuEntryAddress((uint16_t)n)->afterDrawCb = draw_row_stars;
    }

    if (s_run.round > 0 || s_run.out)
        round_result(s_run.out ? s_run.round : s_run.round - 1, how, sizeof how);
    if (s_run.out && champions)                     /* lost the bonus match */
        swos_io_snprintf(buf, sizeof buf, "CHAMPIONS! BONUS: %s", how);
    else if (s_run.out)
        swos_io_snprintf(buf, sizeof buf, "%s: OUT IN THE %s", how, k_roundNames[s_run.round]);
    else if (s_run.round == BONUS + 1)
        swos_io_snprintf(buf, sizeof buf, "LEGENDS! BONUS: %s", how);
    else if (champions)
        swos_io_snprintf(buf, sizeof buf, "CHAMPIONS! FINAL: %s", how);
    else if (s_run.round > 0)
        swos_io_snprintf(buf, sizeof buf, "%s", how);
    else
        swos_io_snprintf(buf, sizeof buf, "WIN SIX TIES TO LIFT THE CUP");
    row(ROW_STATUS, 151, buf, ACT_NONE,
        champions ? COL_GREEN : s_run.out ? COL_RED : COL_NONE);
    CalcMenuEntryAddress(ROW_STATUS)->dwHeight = 9;

    if (!finished) {
        swos_io_snprintf(buf, sizeof buf, "PLAY %s", k_roundNames[s_run.round]);
        row(ROW_PLAY, 170, buf, ACT_PLAY, COL_GREEN);
#ifdef SWOS_TEST_RULES
        row(ROW_SKIP, 207, "SKIP ROUND (TESTER BUILD)", ACT_SKIP, COL_BLUE);
#endif
    } else {
        row(ROW_PLAY, 170, "NEW DRAW", ACT_NEW, COL_GREEN);
    }
    row(ROW_EXIT, 189, "EXIT", ACT_EXIT, COL_EXIT);
}

/* Match the familiar team-type chooser: four large green buttons and red EXIT. */
static void button(int32_t n, int32_t y, const char *label, int32_t action)
{
    row(n, y, label, action, COL_GREEN);
    MenuEntry *e = CalcMenuEntryAddress((uint16_t)n);
    e->x = 72; e->dwWidth = 176; e->dwHeight = 25;
}

static void back_button(const char *label)
{
    row(ROW_EXIT, 185, label, ACT_EXIT, COL_EXIT);
    MenuEntry *e = CalcMenuEntryAddress(ROW_EXIT);
    e->x = 110; e->dwWidth = 100; e->dwHeight = 15;
}

static void specials_screen(void)
{
    row(ROW_HEADER, 0, "CHALLENGE CUP - CHOOSE YOUR TEAM", ACT_NONE, COL_HEADER);
    button(2, 35, "CHOOSE TEAM", ACT_CHOOSE);
    button(3, 70, "CHOOSE RANDOM TEAM", ACT_RANDOM_CLUB);
    button(4, 105, "CHOOSE NATIONAL TEAM", ACT_CHOOSE_NATIONAL);
    button(5, 140, "CHOOSE RANDOM NATIONAL TEAM", ACT_RANDOM_NATIONAL);
    back_button("EXIT");
}

static void rating_screen(void)
{
    const ChallengeGroups *groups = ChallengeGroups_Current();
    row(ROW_HEADER, 0, s_kind == CUP_CLUB ? "RANDOM CLUB - CHOOSE STARS"
                                         : "RANDOM NATION - CHOOSE STARS", ACT_NONE, COL_HEADER);
    for (int32_t rating = 1; rating <= CHALLENGE_GROUP_COUNT; rating++) {
        char label[24];
        const int32_t available = groups && groups->offsets[s_kind][rating] >
                                            groups->offsets[s_kind][rating - 1];
        swos_io_snprintf(label, sizeof label, "%d%s STARS", rating / 2, rating & 1 ? ".5" : "");
        row(rating, 40 + ((rating - 1) / 3) * 40, label,
            available ? ACT_RATING_FIRST + rating : ACT_NONE, available ? COL_GREEN : COL_NONE);
        MenuEntry *e = CalcMenuEntryAddress((uint16_t)rating);
        e->x = (uint16_t)(16 + ((rating - 1) % 3) * 98);
        e->dwWidth = 92; e->dwHeight = 25;
    }
    if (!groups)
        row(ROW_STATUS + 2, 160, "NO GROUPS FOR THIS WORLD", ACT_NONE, COL_NONE);
    back_button("BACK");
}

static void confirm_screen(void)
{
    char name[kNameBytes + 1];
    row(ROW_HEADER, 0, "CHALLENGE CUP - YOUR TEAM", ACT_NONE, COL_HEADER);
    row(ROW_TEAM, 35, team_name(&s_selected, name), ACT_NONE, COL_NONE);
    CalcMenuEntryAddress(ROW_TEAM)->afterDrawCb = draw_row_stars;
    button(2, 80, "CREATE CHALLENGE", ACT_START);
    if (s_randomSelection)
        button(3, 120, "DRAW ANOTHER TEAM", ACT_RANDOM);
    back_button("BACK");
}

void Specials_MenuInit(void)
{
    int32_t i, first = -1, prev = -1;

    for (i = 0; i < kRows; i++) {
        MenuEntry *e = CalcMenuEntryAddress((uint16_t)i);
        e->isInvisible = e->isDisabled = 1;
        e->leftEntry = e->rightEntry = e->upEntry = e->downEntry = -1;
        e->afterDrawCb = 0;
        s_actions[i] = ACT_NONE;
    }
    if (s_screen == SCREEN_CUP)
        cup_screen();
    else if (s_screen == SCREEN_RATING)
        rating_screen();
    else if (s_screen == SCREEN_CONFIRM)
        confirm_screen();
    else
        specials_screen();
    for (i = 0; i < kRows; i++)         /* the buttons, top to bottom */
        if (s_actions[i]) {
            if (first < 0)
                first = i;
            if (prev >= 0) {
                CalcMenuEntryAddress((uint16_t)prev)->downEntry = (int8_t)i;
                CalcMenuEntryAddress((uint16_t)i)->upEntry = (int8_t)prev;
            }
            prev = i;
        }
    if (s_screen == SCREEN_RATING) {
        /* Move spatially through the 3x3 rating grid; skip empty categories. */
        for (int32_t n = 1; n <= 9; n++) {
            if (!s_actions[n]) continue;
            MenuEntry *e = CalcMenuEntryAddress((uint16_t)n);
            e->leftEntry = e->rightEntry = -1;
            for (int32_t j = n - 1; j >= 1 && (j - 1) / 3 == (n - 1) / 3; j--)
                if (s_actions[j]) { e->leftEntry = (int8_t)j; break; }
            for (int32_t j = n + 1; j <= 9 && (j - 1) / 3 == (n - 1) / 3; j++)
                if (s_actions[j]) { e->rightEntry = (int8_t)j; break; }
            for (int32_t j = n - 3; j >= 1; j -= 3)
                if (s_actions[j]) { e->upEntry = (int8_t)j; break; }
            e->downEntry = ROW_EXIT;
            for (int32_t j = n + 3; j <= 9; j += 3)
                if (s_actions[j]) { e->downEntry = (int8_t)j; break; }
        }
    }
    SetCurrentEntry((uint16_t)first);
}

void Specials_MenuSelect(MenuEntry *entry)
{
    if (entry->ordinal >= kRows)
        return;
    s_action = s_actions[entry->ordinal];
    if (s_action)
        SetExitMenuFlag();
}

void Specials_Request(void)
{
    s_requested = 1;
}

int32_t Specials_TakeRequest(void)
{
    int32_t r = s_requested;
    s_requested = 0;
    return r;
}

static int32_t show_screens(void)
{
    while (!_quitToDos) {
        s_action = ACT_NONE;
        ShowMenu(_specialsMenu);
        if (_quitToDos)
            break;
        if (s_screen == SCREEN_SPECIALS) {
            s_selectedValid = 0;
            if (s_action == ACT_CHOOSE || s_action == ACT_CHOOSE_NATIONAL) {
                s_kind = s_action == ACT_CHOOSE_NATIONAL ? CUP_NATIONAL : CUP_CLUB;
                s_randomSelection = 0;
                choose_team();
                if (s_selectedValid) s_screen = SCREEN_CONFIRM;
            } else if (s_action == ACT_RANDOM_CLUB || s_action == ACT_RANDOM_NATIONAL) {
                s_kind = s_action == ACT_RANDOM_NATIONAL ? CUP_NATIONAL : CUP_CLUB;
                s_randomSelection = 1;
                s_screen = SCREEN_RATING;
            } else {
                return 1;
            }
        } else if (s_screen == SCREEN_RATING) {
            if (s_action > ACT_RATING_FIRST && s_action <= ACT_RATING_FIRST + CHALLENGE_GROUP_COUNT) {
                s_rating = s_action - ACT_RATING_FIRST;
                s_selectedValid = 0;
                random_team();
                if (s_selectedValid) s_screen = SCREEN_CONFIRM;
            } else {
                s_screen = SCREEN_SPECIALS;
            }
        } else if (s_screen == SCREEN_CONFIRM) {
            if (s_action == ACT_START) {
                if (new_run(s_kind)) s_screen = SCREEN_CUP;
            } else if (s_action == ACT_RANDOM) {
                random_team();
            } else {
                s_screen = s_randomSelection ? SCREEN_RATING : SCREEN_SPECIALS;
            }
        } else if (s_action == ACT_PLAY) {
            play_round();
        } else if (s_action == ACT_NEW) {
            new_run(s_run.cup);
#ifdef SWOS_TEST_RULES
        } else if (s_action == ACT_SKIP) {
            skip_round();
#endif
        } else {
            /* Exit directly to main, retaining the run for CONTINUE / SAVE
             * just like the other competitions. */
            return 0;
        }
    }
    return 0;
}

int32_t Specials_Show(void)
{
    s_screen = SCREEN_SPECIALS;
    s_selectedValid = 0;
    return show_screens();
}

void ChallengeCup_Continue(void)
{
    s_screen = SCREEN_CUP;
    s_selected = s_run.underdog;
    s_selectedValid = 1;
    s_kind = s_run.cup;
    show_screens();
}
