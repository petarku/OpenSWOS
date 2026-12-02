/*
 * career_run.c -- a career played through by the game itself (include/career_run.h).
 */
#include "career_run.h"
#include "menu_system.h"
#include "game_types.h"
#include "mod_api.h"

extern uint8_t  _currentMenu[];
extern volatile uint16_t _shortFire;
extern uint8_t  _pl1Fire;
extern uint16_t _currentSeasonShowing;
extern uint16_t _seasonFinished;
extern volatile uint16_t _seasonUpdateInProgress;
extern uint16_t _youreSacked;

extern void CareerOverInit(void);
extern void ContestMenuInit(void);
extern void DIYLeagueTournamentInit(void);
extern void DIYCupInit(void);
extern void PlayMatchMenuInit(void);
extern void JobOffersInit(void);
extern void GotJobOfferInit(void);
extern void ContinueCareer(void);
extern void PlayMatchMenu(MenuEntry *);
extern void JobOffersMenu(void);
extern void JobOffersMenuRetired(void);
extern void JobOffersCommon(MenuEntry *);
extern void AcceptJobOffer(void);
extern void PlayMatchSelected(void);
extern void DIYLeagueTournamentNextMatch(void);
extern void DIYLeagueTournamentViewResult(MenuEntry *);
extern void DIYLeagueTournamentResult(MenuEntry *);
extern void DIYLeagueTournamentExit(void);
extern void DIYCupOnSelect1(void);                  /* its first button: next match / round */
extern void DIYCupOnSelect5(MenuEntry *);           /* RESULT */
extern void DIYCupOnSelect8(MenuEntry *);           /* VIEW RESULT */
extern void DIYCupOnSelect10(void);                 /* EXIT */
extern void MenuSystem_LatchSeasonSkip(void);

volatile int32_t gCareerRunSeasons;
volatile int32_t gCareerRunState;
volatile int32_t gCareerRunEnds;
volatile int32_t gCareerRunPasses;
volatile int32_t gCareerRunSackings;
volatile int32_t gCareerRunQuiet;
volatile int32_t gCareerRunShow;
volatile int32_t gCareerRunStopAtEnd;
volatile int32_t gCareerRunRollover;
volatile int32_t gCareerRunCallups;

int32_t CareerRun_Active(void) { return gCareerRunSeasons > 0; }

static int32_t s_running;
static int32_t s_endSeason;     /* the season whose end screen was counted last */
static int32_t s_seasonOver;    /* its end-of-season update was seen running */
static int32_t s_sackSeen;      /* this sacking is counted */
static int32_t s_continuing;    /* the last season is played: on to the next one's screen */

/* The entry whose onSelect is fn, if a player could fire it, or -1. */
static int32_t entry_with(MenuEntryFn fn)
{
    const Menu *menu = (const Menu *)_currentMenu;
    uint16_t i;
    for (i = 0; i < menu->numEntries; i++) {
        const MenuEntry *e = CalcMenuEntryAddress(i);
        if (e->onSelect == fn && !e->isInvisible && !e->isDisabled)
            return i;
    }
    return -1;
}

/* Select the first of fns[] that is showing; 0 if none is. */
static int32_t select_first(const MenuEntryFn *fns, int32_t n)
{
    int32_t k;
    for (k = 0; k < n; k++) {
        int32_t i = entry_with(fns[k]);
        if (i >= 0) {
            SetCurrentEntry((uint16_t)i);
            return 1;
        }
    }
    return 0;
}

/* Where a run ends, whatever the reason: a debugger breaks HERE (by symbol) to be told,
 * instead of stopping the game every so often to ask. Like MenuInputInjectPoint. */
__attribute__((used, externally_visible, noinline))
void CareerRun_Stopped(void)
{
    __asm__ volatile("" ::: "memory");
}

static void stop(int32_t state)
{
    gCareerRunSeasons = 0;
    gCareerRunState = state;
    s_running = 0;
    if (gCareerRunQuiet) {
        gCareerRunQuiet = 0;
        DrawMenu();                     /* the screen it stopped on, painted at last */
    }
    CareerRun_Stopped();
}

/* The career's end-of-season screen -- which is ALSO where a manager sacked in mid-season
 * lands (bad results; the first run counted that as its season, 2026-11-09). A season is
 * played only when its end-of-season update ran, or its fixtures are out. Either way, on
 * with the career: CONTINUE CAREER, or, sacked, the first job offer -- unless that was the
 * last season asked for. */
static void career_screen(void)
{
    static const MenuEntryFn go[] = {
        (MenuEntryFn)ContinueCareer, (MenuEntryFn)JobOffersMenuRetired, (MenuEntryFn)JobOffersMenu };

    if (s_seasonOver || _seasonFinished != 0) {
        s_seasonOver = 0;
        if (s_endSeason != (int32_t)_currentSeasonShowing) {
            s_endSeason = (int32_t)_currentSeasonShowing;
            gCareerRunEnds++;
            if (gCareerRunSeasons <= 1) {
                /* The last one asked for: CONTINUE CAREER all the same, and stop on the new
                 * season's own screen (CareerRun_Tick) -- a run hands over a career that can
                 * be played on, not its end-of-season screen. Without CONTINUE (the last
                 * season of the career) this screen is where it ends. */
                if (gCareerRunStopAtEnd || entry_with((MenuEntryFn)ContinueCareer) < 0) {
                    stop(CAREER_RUN_DONE);
                    return;
                }
                s_continuing = 1;
            } else
                gCareerRunSeasons--;
        }
    } else if (_youreSacked != 0 && !s_sackSeen) {
        s_sackSeen = 1;
        gCareerRunSackings++;
    }
    if (!select_first(go, 3)) {
        stop(CAREER_RUN_OVER);
        return;
    }
    _shortFire = 1;
}

/* A national coach's squad short of its 20 (the job's first season, a retirement): called up
 * as career_autopilot.c's national_callups does (the PC golden test's), so a national career
 * runs too -- the nation's dearest players, from its home league's clubs first, then every
 * club. 1 when it called some up (the career screen is set up again). */
static int32_t national_callups(void)
{
    extern uint16_t _isNationalSelector, _careerNumPlayers;
    extern uint8_t  _nationalTeamNationality, _nationalTeamFileId;
    extern int32_t  Career_PeekTeam(uint16_t teamId, TeamFileEx *out);
    extern void     Career_ShowAddInternationalPlayerDialog(uint16_t homeOrAbroadFlag);
    extern void     SetNationalSelectorButtons(void);
    extern void     ContestMenuOnReturn(void);
    enum { kMax = 400 };
    static struct { uint16_t team, slot, price; } cand[kMax];
    static TeamFileEx t;
    int32_t n, added = 0, pass, f, o, p, i, j;
    if (_isNationalSelector == 0 || _careerNumPlayers >= 20)
        return 0;
    for (pass = 0; pass < 2 && _careerNumPlayers < 20; pass++) {
        n = 0;
        for (f = 0; f < 100 && n < kMax; f++) {
            if ((pass == 0) != (f == _nationalTeamFileId) || f == 72 || (f >= 80 && f <= 85))
                continue;
            for (o = 0; o < 256 && n < kMax; o++) {
                const uint16_t team = (uint16_t)(f << 8 | o);
                if (!Career_PeekTeam(team, &t))
                    break;
                for (p = 0; p < 16 && n < kMax; p++)
                    if ((uint8_t)t.players[p].playerName[0] != 0xFF &&
                        (uint8_t)t.players[p].nationality == _nationalTeamNationality) {
                        cand[n].team = team;
                        cand[n].slot = (uint16_t)p;
                        cand[n].price = (uint8_t)t.players[p].price;
                        n++;
                    }
            }
        }
        for (i = 1; i < n; i++)         /* dearest first, then team and slot */
            for (j = i; j > 0 && (cand[j].price > cand[j - 1].price ||
                                  (cand[j].price == cand[j - 1].price &&
                                   (cand[j].team < cand[j - 1].team ||
                                    (cand[j].team == cand[j - 1].team && cand[j].slot < cand[j - 1].slot)))); j--) {
                const __typeof__(cand[0]) x = cand[j];
                cand[j] = cand[j - 1];
                cand[j - 1] = x;
            }
        for (i = 0; i < n && _careerNumPlayers < 20; i++) {
            const uint16_t before = _careerNumPlayers;
            if (ModApi_CallUpPlayer(cand[i].team, cand[i].slot) != 0)
                continue;
            Career_ShowAddInternationalPlayerDialog(2);
            if (_careerNumPlayers > before)
                added++;
        }
    }
    gCareerRunCallups += added;
    ContestMenuOnReturn();
    SetNationalSelectorButtons();
    return added > 0;
}

void CareerRun_Tick(void)
{
    const Menu *menu;

    if (gCareerRunSeasons <= 0) {
        if (s_running)                  /* called off from outside (the harness's time-out) */
            stop(CAREER_RUN_IDLE);
        return;
    }
    menu = (const Menu *)_currentMenu;
    if (!s_running) {
        s_running = 1;
        gCareerRunEnds = 0;
        gCareerRunPasses = 0;
        gCareerRunSackings = 0;
        s_seasonOver = 0;
        s_sackSeen = 0;
        /* gCareerRunRollover: no season to play -- only on from here (the end-of-season
         * screen, or the results and tables after it) to the next season's own screen. */
        s_continuing = gCareerRunRollover != 0;
        gCareerRunRollover = 0;
        gCareerRunQuiet = gCareerRunShow == 0;
        /* Started ON a season-end screen: that season is over already, not one to count. */
        s_endSeason = menu->onInit == CareerOverInit ? (int32_t)_currentSeasonShowing : -1;
    }
    if (Menu_IsMainMenu()) {
        stop(CAREER_RUN_LEFT);
        return;
    }
    gCareerRunState = CAREER_RUN_RUNNING;
    gCareerRunPasses++;
    MenuSystem_LatchSeasonSkip();       /* the season-end result screens: no dwell */

    if (_seasonUpdateInProgress != 0)
        s_seasonOver = 1;               /* the end-of-season update is running */
    if (_youreSacked == 0)
        s_sackSeen = 0;

    if (menu->onInit == CareerOverInit) {
        career_screen();
    } else if (menu->onInit == ContestMenuInit && s_continuing) {
        stop(CAREER_RUN_DONE);          /* the new season's screen: the run is done */
    } else if (menu->onInit == ContestMenuInit && national_callups()) {
        /* a national coach's squad filled: PLAY MATCH on the next pass */
    } else if (menu->onInit == ContestMenuInit) {
        /* The career's own screen: PLAY MATCH, which opens the match day's table. Never
         * NEXT MATCH: for the player's club that goes straight to the squad screen to PLAY
         * the match, with no VIEW RESULT to take (a real match started, 2026-11-09). */
        static const MenuEntryFn table[] = { PlayMatchMenu };
        select_first(table, 1);
        _shortFire = 1;
    } else if (menu->onInit == DIYLeagueTournamentInit) {
        /* The match-day screen: on with the fixtures, each by its RESULT -- the club's own
         * goes to the squad screen's VIEW RESULT. Never "- MATCH -": that plays it. EXIT,
         * where the screen opens, only once none of these is showing. */
        static const MenuEntryFn play[] = {
            (MenuEntryFn)DIYLeagueTournamentNextMatch, DIYLeagueTournamentViewResult,
            DIYLeagueTournamentResult, (MenuEntryFn)DIYLeagueTournamentExit };
        select_first(play, 4);
        _shortFire = 1;
    } else if (menu->onInit == DIYCupInit) {
        /* A cup's match-day screen, the same way: its first button (the next match, the next
         * round), VIEW RESULT, RESULT, and EXIT by name -- it opens on MATCH, which firing
         * "the selection" played (2026-11-09: the first real match a run started). */
        static const MenuEntryFn play[] = {
            (MenuEntryFn)DIYCupOnSelect1, DIYCupOnSelect8, DIYCupOnSelect5,
            (MenuEntryFn)DIYCupOnSelect10 };
        select_first(play, 4);
        _shortFire = 1;
    } else if (menu->onInit == PlayMatchMenuInit) {
        /* The squad screen: VIEW RESULT (or PLAY MATCH) is the entry PlayMatchSelected, which
         * goes on only when it sees a player's fire -- the menu's press and player 1's. */
        static const MenuEntryFn go[] = { (MenuEntryFn)PlayMatchSelected };
        select_first(go, 1);
        _shortFire = 1;
        _pl1Fire = 1;
    } else if (menu->onInit == JobOffersInit) {
        static const MenuEntryFn offer[] = { JobOffersCommon };
        select_first(offer, 1);
        _shortFire = 1;
    } else if (menu->onInit == GotJobOfferInit) {
        static const MenuEntryFn accept[] = { (MenuEntryFn)AcceptJobOffer };
        select_first(accept, 1);
        _shortFire = 1;
    } else {
        _shortFire = 1;                 /* any other screen: fire on its selection */
    }
}
