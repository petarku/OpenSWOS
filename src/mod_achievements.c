/*
 * mod_achievements.c -- the achievements mod (canonical, bin/mods/achievements; docs/MODS.md §38).
 * Both targets.
 *
 * Things done in a match, each unlocked once and kept: a goal, a header, a hat-trick, a goal from
 * a corner or a free kick (within 5 seconds of it being taken, before any other stoppage), a
 * penalty, a booking, a sending-off. Only what a team the player controls does, AT THAT MOMENT
 * (ModApi_TeamControl: the computer's team, or one F1 AUTOPLAY has taken, never counts), in an
 * offline match really played (ModApi_OfflineMatch: not online, not a rig; not a training game).
 * Own goals and shoot-out kicks are not goals here.
 *
 * Unlocked during the match, saved at its final whistle, told after it (matchLeft: back in the
 * menus, one box each -- the game's error box on the Amiga, a dialog on the PC). EDIT ->
 * ACHIEVEMENTS (SWOS United's menus2020 EDIT / EXTRAS screen, through this mod's "achievements"
 * service) lists them, DONE or NOT YET, and how to get the one the cursor is on.
 *
 * Reads the match, never changes it: no match state, nothing a rollback or a recording sees.
 *
 * Kept in the save folder, by each achievement's id (a new one is added at the end of kAch; an id
 * is never renamed):
 *   the PC     mods/achievements/achievements.json
 *              { "format": "openswos-achievements", "version": 1, "unlocked": [ "header", ... ] }
 *   the Amiga  save/achievements_ACHIEVE.BIN (no JSON there, docs/DATA_BSON.md): "OSWACHV", a
 *              version byte (1), a count byte, then each unlocked one's id in 16 bytes, 0-padded.
 */
#include "mod_api.h"
#ifdef SWOS_SDL_BUILD
#include "mjson.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLUG "achievements"

extern void SetExitMenuFlag(void);

enum { A_FIRST_GOAL, A_HEADER, A_HAT_TRICK, A_CORNER, A_FREE_KICK, A_PENALTY, A_BOOKED, A_SENT_OFF, kCount };

static const struct {
    const char *id;         /* the saves' name for it: never changed */
    const char *name;       /* the screens' */
    const char *how;        /* the list's help line */
} kAch[kCount] = {
    [A_FIRST_GOAL] = { "first-goal", "FIRST GOAL", "SCORE A GOAL" },
    [A_HEADER]     = { "header",     "HEADER",     "SCORE WITH A HEADER" },
    [A_HAT_TRICK]  = { "hat-trick",  "HAT-TRICK",  "ONE PLAYER SCORES THREE IN A MATCH" },
    [A_CORNER]     = { "corner",     "CORNER",     "SCORE WITHIN 5 SECONDS OF YOUR CORNER" },
    [A_FREE_KICK]  = { "free-kick",  "FREE KICK",  "SCORE WITHIN 5 SECONDS OF YOUR FREE KICK" },
    [A_PENALTY]    = { "penalty",    "PENALTY",    "SCORE A PENALTY IN THE MATCH" },
    [A_BOOKED]     = { "booked",     "BOOKED",     "ONE OF YOUR PLAYERS IS BOOKED" },
    [A_SENT_OFF]   = { "sent-off",   "SENT OFF",   "ONE OF YOUR PLAYERS IS SENT OFF" },
};

enum { kSetPieceSeconds = 5 };

static uint8_t s_done[kCount];          /* unlocked (kept) */
static uint8_t s_fresh[kCount];         /* unlocked in the match just played: told after it */
static int32_t s_read;                  /* the file read */
static int8_t  s_goals[2][16];          /* this match's goals by each team's players (a hat-trick) */

static int32_t find(const char *id)
{
    for (int32_t i = 0; i < kCount; i++)
        if (strcmp(id, kAch[i].id) == 0)
            return i;
    return -1;
}

/* ---- the file ---- */

#ifdef SWOS_SDL_BUILD
static void load(void)
{
    uint32_t size = 0;
    char *json;
    if (s_read)
        return;
    s_read = 1;
    json = (char *)ModApi_LoadFile(SLUG, "achievements.json", &size);
    if (!json)
        return;
    for (int32_t i = 0; i < 64; i++) {
        char q[32], id[24];
        snprintf(q, sizeof q, "$.unlocked[%d]", (int)i);
        if (mjson_get_string(json, (int)size, q, id, (int)sizeof id) < 0)
            break;
        const int32_t k = find(id);
        if (k >= 0)
            s_done[k] = 1;
    }
    free(json);
}

static void save(void)
{
    char buf[1024];
    int32_t n = snprintf(buf, sizeof buf, "{\n \"format\": \"openswos-achievements\",\n \"version\": 1,\n \"unlocked\": [");
    int32_t written = 0;
    for (int32_t i = 0; i < kCount; i++)
        if (s_done[i])
            n += snprintf(buf + n, sizeof buf - (size_t)n, "%s\"%s\"", written++ ? ", " : " ", kAch[i].id);
    n += snprintf(buf + n, sizeof buf - (size_t)n, " ]\n}\n");
    if (ModApi_SaveFile(SLUG, "achievements.json", buf, (uint32_t)n) != 0)
        fprintf(stderr, "[achievements] could not save\n");
}
#else
enum { kIdLen = 16 };

static void load(void)
{
    uint32_t size = 0;
    const uint8_t *p;
    if (s_read)
        return;
    s_read = 1;
    p = (const uint8_t *)ModApi_LoadFile(SLUG, "ACHIEVE.BIN", &size);
    if (!p)
        return;
    if (size >= 9 && memcmp(p, "OSWACHV", 7) == 0 && p[7] == 1)
        for (uint32_t i = 0; i < p[8] && 9 + (i + 1) * kIdLen <= size; i++) {
            char id[kIdLen + 1];
            memcpy(id, p + 9 + i * kIdLen, kIdLen);
            id[kIdLen] = 0;
            const int32_t k = find(id);
            if (k >= 0)
                s_done[k] = 1;
        }
    free((void *)p);
}

static void save(void)
{
    static uint8_t buf[9 + kCount * kIdLen];
    uint32_t count = 0;
    memset(buf, 0, sizeof buf);
    memcpy(buf, "OSWACHV", 7);
    buf[7] = 1;
    for (int32_t i = 0; i < kCount; i++)
        if (s_done[i])
            memcpy(buf + 9 + count++ * kIdLen, kAch[i].id, strlen(kAch[i].id));
    buf[8] = (uint8_t)count;
    if (ModApi_SaveFile(SLUG, "ACHIEVE.BIN", buf, 9 + count * kIdLen) != 0)
        fprintf(stderr, "[achievements] could not save\n");
}
#endif

/* ---- the match ---- */

static int32_t counts(int32_t team)
{
    if (team < 0 || team > 1 || !ModApi_OfflineMatch() || ModApi_TrainingMatch())
        return 0;
    if (getenv("SWOS_ACHIEVEMENTS_TEST"))   /* (the tests: the computer's teams count too) */
        return 1;
    return ModApi_TeamControl(team) != MODSIDE_CPU;
}

/* ---- in the match: ACHIEVEMENT UNLOCKED in the middle of the screen, blinking for a few seconds
 * (which one is told after the match). Real time (ModApi_Ticks: the Amiga's VBlanks), so a pause
 * or the goal's replay does not hold it; hidden while a replay shows. Drawing only. ---- */
static const char kFlashText[] = "ACHIEVEMENT UNLOCKED";
enum { kFlashMs = 3000, kBlinkMs = 250 };
static uint32_t s_flashAt;
static uint8_t  s_flashing;

static int32_t flash_shown(void)
{
    if (!s_flashing)
        return 0;
    const uint32_t t = ModApi_Ticks() - s_flashAt;
    if (t >= kFlashMs) {
        s_flashing = 0;
        return 0;
    }
    return !ModApi_InReplay() && (t / kBlinkMs) % 2 == 0;
}

#ifdef SWOS_SDL_BUILD
static void flash_drawn(void)
{
    int32_t w, h;
    if (!flash_shown())
        return;
    ModApi_ScreenSize(&w, &h);
    (void)w;
    ModApi_DrawText((320 - ModApi_TextWidth(kFlashText, 0)) / 2, h / 2 - 24, 2 /* kWhiteText2 */, kFlashText, 0);
}
#else
#include "mod_canvas.h"
enum { FLASH_WQ = 12, FLASH_H = 12 };   /* (the big font's line; 192 wide) */
static uint8_t s_flashPix[FLASH_WQ * 16 * FLASH_H];
SWOS_CHIP_BSS static uint16_t s_flashData[CANVAS_PLANES_WORDS(FLASH_WQ, FLASH_H)];
SWOS_CHIP_BSS static uint16_t s_flashMask[CANVAS_PLANES_WORDS(FLASH_WQ, FLASH_H)];
static Canvas  s_flash;
static int16_t s_flashW;

/* the Amiga: a sprite (the match frame keeps what is drawn into it), painted once, drawn at the end
 * of each frame's sprites while it shows -- the autoplay mod's AUTO-PLAY's way */
static void flash_sprites_end(void)
{
    if (!flash_shown())
        return;
    if (!s_flash.pix) {
        s_flashW = (int16_t)canvas_text_width(kFlashText, 1);
        canvas_init(&s_flash, FLASH_WQ, FLASH_H, s_flashPix, s_flashData, s_flashMask);
        canvas_size(&s_flash, (int16_t)(s_flashW + 1), FLASH_H);
        canvas_fill(&s_flash, 0);
        canvas_text(&s_flash, 0, 0, kFlashText, 1);
        canvas_publish(&s_flash);
    }
    if (s_flash.g.nlines > 0)
        DrawSpriteClipped(&s_flash.g, (int16_t)((SCREEN_WIDTH - s_flashW) / 2), (int16_t)(SCREEN_HEIGHT / 2 - 30));
}
#endif

static void unlock(int32_t k)
{
    load();
    if (s_done[k])
        return;
    s_done[k] = s_fresh[k] = 1;
    s_flashAt = ModApi_Ticks();
    s_flashing = 1;
    fprintf(stderr, "[achievements] unlocked %s minute %d\n", kAch[k].id, (int)ModApi_MatchMinute());
}

static void match_start(void)
{
    memset(s_goals, 0, sizeof s_goals);
    s_flashing = 0;
    load();
}

static void match_event(const ModMatchEvent *e)
{
    if (!counts(e->team))
        return;
    switch (e->kind) {
    case MODEVENT_GOAL:
    case MODEVENT_PENALTY_GOAL: {
        unlock(A_FIRST_GOAL);
        if (e->kind == MODEVENT_PENALTY_GOAL)
            unlock(A_PENALTY);
        if (e->kind == MODEVENT_GOAL && (e->arg & MODGOAL_HEADER))
            unlock(A_HEADER);
        if (e->player >= 0 && e->player < 16 && ++s_goals[e->team][e->player] >= 3)
            unlock(A_HAT_TRICK);
        ModSetPiece sp;
        const uint32_t fps = (uint32_t)ModApi_FrameRate();
        if (getenv("SWOS_ACHIEVEMENTS_TEST")) {
            const int32_t have = ModApi_LastSetPiece(&sp);
            fprintf(stderr, "[achievements] goal kind %d team %d player %d header %d minute %d; set piece %d team %d %u frames ago (%u a second)\n",
                    (int)e->kind, (int)e->team, (int)e->player, (int)(e->arg & MODGOAL_HEADER), (int)e->minute,
                    have ? (int)sp.kind : 0, have ? (int)sp.team : -1, have ? (unsigned)(e->frame - sp.frame) : 0u,
                    (unsigned)fps);
        }
        if (e->kind == MODEVENT_GOAL && ModApi_LastSetPiece(&sp) && sp.team == e->team &&
            e->frame - sp.frame <= kSetPieceSeconds * (fps ? fps : 50))
            unlock(sp.kind == MODSETPIECE_CORNER ? A_CORNER : A_FREE_KICK);
        break;
    }
    case MODEVENT_YELLOW_CARD:
        unlock(A_BOOKED);
        break;
    case MODEVENT_SECOND_YELLOW:
        unlock(A_BOOKED);
        unlock(A_SENT_OFF);
        break;
    case MODEVENT_RED_CARD:
        unlock(A_SENT_OFF);
        break;
    default:
        break;
    }
}

static void match_ended(const ModMatchResult *result)
{
    (void)result;
    for (int32_t i = 0; i < kCount; i++)
        if (s_fresh[i]) {
            save();
            return;
        }
}

/* Back in the menus: a box for each one unlocked in the match. */
static void match_left(void)
{
    for (int32_t i = 0; i < kCount; i++) {
        if (!s_fresh[i])
            continue;
        s_fresh[i] = 0;
        if (getenv("SWOS_ACHIEVEMENTS_TEST") && getenv("SWOS_ACHIEVEMENTS_NO_BOX"))
            continue;
#ifdef SWOS_SDL_BUILD
        static const char *const kOk[1] = { "OK" };
        char text[80];
        snprintf(text, sizeof text, "%s|%s", kAch[i].name, kAch[i].how);
        ModApi_ShowDialog("ACHIEVEMENT UNLOCKED", text, kOk, 1, 0);
#else
        char text[48];
        snprintf(text, sizeof text, "ACHIEVEMENT: %s", kAch[i].name);
        ModApi_ShowError(text);
#endif
    }
}

/* ---- EDIT -> ACHIEVEMENTS (achievementsMenu.json: the challenges list's layout) ---- */

enum { kRows = 8 };
enum { M_header = 0, M_subTitle, M_label0, M_note = M_label0 + 2 * kRows, M_exit };

static char s_sub[32];

static void list_draw(void)
{
    int32_t done = 0;
    load();
    ModApi_MenuText(M_header, "ACHIEVEMENTS");
    for (int32_t i = 0; i < (int32_t)kRows; i++) {
        const int32_t shown = i < (int32_t)kCount;
        ModApi_MenuVisible(M_label0 + 2 * i, shown);
        ModApi_MenuVisible(M_label0 + 2 * i + 1, shown);
        if (!shown)
            continue;
        done += s_done[i];
        ModApi_MenuText(M_label0 + 2 * i, kAch[i].name);
        ModApi_MenuText(M_label0 + 2 * i + 1, s_done[i] ? "DONE" : "NOT YET");
    }
    snprintf(s_sub, sizeof s_sub, "%d OF %d DONE", (int)done, (int)kCount);
    ModApi_MenuText(M_subTitle, s_sub);
    const int32_t cur = ModApi_MenuCurrentEntry();
    const int32_t row = cur >= M_label0 && cur < M_note ? (cur - M_label0) / 2 : -1;
    ModApi_MenuText(M_note, row >= 0 && row < kCount ? kAch[row].how : "");
}

static void list_init(void)
{
    const int32_t n = (int32_t)kCount < (int32_t)kRows ? (int32_t)kCount : (int32_t)kRows;
    for (int32_t i = 0; i < n; i++) {
        const int32_t v = M_label0 + 2 * i + 1;
        ModApi_MenuNav(v, i ? v - 2 : -1, i + 1 < n ? v + 2 : M_exit);
    }
    ModApi_MenuNav(M_exit, M_label0 + 2 * n - 1, -1);
    list_draw();
}

static void pick(void) { }

static void list_exit(void) { SetExitMenuFlag(); }

/* The "achievements" service: "open" shows the list (menus2020's EDIT -> ACHIEVEMENTS). */
static int32_t service(const char *method, const char *args, char *out, uint32_t cap)
{
    (void)args;
    if (out && cap)
        out[0] = 0;
    if (strcmp(method, "available") == 0)  /* (the mod is on: menus2020 shows its row) */
        return 0;
    if (strcmp(method, "open") == 0) {
        ModApi_ShowMenu(SLUG "/achievementsMenu");
        return 0;
    }
    return -1;
}

#ifdef SWOS_SDL_BUILD
/* The test's matches: player 1, when he has team 0, taps fire every second, so the restarts his
 * team takes (which wait for him) are taken. */
static void test_frame(void)
{
    static uint32_t calls;             /* (the match's frame count stays 0 until the ball is in play) */
    if (getenv("SWOS_ACHIEVEMENTS_TEST") && ModApi_ModMatch(SLUG) && ModApi_TeamControl(0) == MODSIDE_PLAYER1 &&
        ++calls % 50 == 0)
        ModApi_PressFire(1, 3);
}

/* SWOS_ACHIEVEMENTS_TEST=<n> (with SWOS_ACHIEVEMENTS_NO_BOX=1, headless): at the first main menu, up
 * to n matches of two random national teams -- the computer's teams count here -- until every
 * achievement is unlocked. In turn each starts from a kick-off, a corner, a penalty or a free kick
 * by the box (ModMatchSetup.restart, team 0's); every other one team 0 is player 1's (nobody at the
 * controls, fire tapped by test_frame), every third one a card is a red. The original books only a
 * team with a human controller, which here never fouls: BOOKED and SENT OFF need a build with the
 * tweaks (make SWOS_TWEAKS=1) and [tweaks] cpu_cards = true in the run's SWOS.ini. Each goal is
 * logged with the last set piece and how long ago it was taken. Then ACHIEVEMENTS TEST PASS (all
 * of them) or FAIL and those missing, and the game quits. Runs against the save folder the run is
 * given: a USERPROFILE of its own, never the player's. */
static void test_menu(void)
{
    static int32_t ran;
    const char *env = getenv("SWOS_ACHIEVEMENTS_TEST");
    if (ran || !env || !ModApi_IsMainMenu())
        return;
    ran = 1;
    int32_t n = atoi(env), m;
    if (n <= 0)
        n = 1;
    load();
    for (m = 0; m < n; m++) {
        int32_t left = 0;
        for (int32_t i = 0; i < kCount; i++)
            left += !s_done[i];
        if (!left)
            break;
        ModMatchSetup setup;
        ModMatchResult r;
        ModApi_DefaultSetup(&setup);
        setup.team[0] = ModApi_RandomTeam();
        do
            setup.team[1] = ModApi_RandomTeam();
        while (setup.team[1] == setup.team[0]);
        /* every other match team 0 is player 1's, nobody at the controls: the original books only a
         * team with a human controller, so a computer-only match shows no card */
        setup.side[0] = m % 2 ? MODSIDE_PLAYER1 : MODSIDE_CPU;
        setup.side[1] = MODSIDE_CPU;
        setup.straightReds = (uint8_t)(m % 3 == 2);   /* (a card a red: a sending-off is rare) */
        setup.stadium = 0;
        setup.replayMenu = 0;
        setup.name = "achievements test";
        /* the first kick-off another break, in turn: none, a corner, a penalty, a free kick by the
         * box (the challenges mod's spot: team 0 attacking the top goal) -- team 0's each */
        static const char *const kFrom[4] = { "", " (from a corner)", " (from a penalty)", " (from a free kick)" };
        static const uint8_t kKind[4] = { MODRESTART_KICK_OFF, MODRESTART_CORNER, MODRESTART_PENALTY,
                                          MODRESTART_FREE_KICK };
        setup.restart.kind = kKind[m % 4];
        setup.restart.team = 0;
        if (m % 4) {
            setup.playingUp = 0;
            setup.kickOff = 0;
        }
        if (m % 4 == 3) {
            setup.restart.x = 336;
            setup.restart.y = 281;
        }
        fprintf(stderr, "[achievements] test match %d: %04x v %04x%s\n", (int)m + 1, (unsigned)setup.team[0],
                (unsigned)setup.team[1], kFrom[m % 4]);
        if (ModApi_PlayMatch(SLUG, &setup, &r) != 0)
            fprintf(stderr, "[achievements] test match %d did not start\n", (int)m + 1);
        match_left();
    }
    int32_t missing = 0;
    char list[160] = "";
    for (int32_t i = 0; i < kCount; i++)
        if (!s_done[i]) {
            missing++;
            strncat(list, " ", sizeof list - strlen(list) - 1);
            strncat(list, kAch[i].id, sizeof list - strlen(list) - 1);
        }
    fprintf(stdout, "ACHIEVEMENTS TEST %s after %d matches%s%s\n", missing ? "FAIL" : "PASS", (int)m,
            missing ? ", missing:" : "", list);
    fflush(stdout);
    fflush(stderr);
    exit(missing ? 1 : 0);
}
#endif

static void init(void)
{
    static const ModHandler kHandlers[] = {
        { "listInit", list_init }, { "listDraw", list_draw }, { "pick", pick }, { "listExit", list_exit },
    };
    ModApi_RegisterHandlers(SLUG, kHandlers, (int32_t)(sizeof kHandlers / sizeof kHandlers[0]));
    ModApi_RegisterService(SLUG, "achievements", service);
}

const ModDef ModDef_achievements = {
    .slug = SLUG,
    .init = init,
    .matchStart = match_start,
    .matchEvent = match_event,
    .matchEnded = match_ended,
    .matchLeft = match_left,
#ifdef SWOS_SDL_BUILD
    .matchDrawn = flash_drawn,
    .menuDrawn = test_menu,
    .matchFrame = test_frame,
#else
    .spritesEnd = flash_sprites_end,
#endif
};
