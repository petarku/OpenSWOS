/*
 * mod_achievements.c -- the achievements mod (canonical, bin/mods/achievements; docs/MODS.md §38).
 * Both targets.
 *
 * Things done in a match, each unlocked once and kept: a goal, a header, a sending-off, a
 * hat-trick, a goal from a corner or a free kick (within 5 seconds of it being taken, before any
 * other stoppage), ten goals in a match, a goal in the 90th minute, one in extra time, 75% of the
 * ball, a penalty, a booking. Only what a team the player controls does, AT THAT MOMENT
 * (ModApi_TeamControl: the computer's team, or one F1 AUTOPLAY has taken, never counts), in an
 * offline match really played (ModApi_OfflineMatch: not online, not a rig; not a training game).
 * Own goals and shoot-out kicks are not goals here.
 *
 * Unlocked during the match ("ACHIEVEMENT UNLOCKED" blinks in the middle of the screen), saved at
 * its final whistle, told after it (matchLeft: back in the menus, one box each -- the game's
 * error box on the Amiga, a dialog on the PC). EDIT -> ACHIEVEMENTS (SWOS United's menus2020 EDIT
 * / EXTRAS screen, through this mod's "achievements" service) lists them, five a page, each with
 * its badge: the art pack in bin/mods/achievements/art/, compiled in as src/achievements_art.inc
 * (scripts/make_achievements_art.py), painted into the menus' backdrop (ModApi_MenuBackdropBegin) in
 * the menus' own 16 colours -- each of the pack's one of them, chosen by eye -- so no palette is
 * changed; the backdrop shows where the pack's background is.
 *
 * Reads the match, never changes it: no match state, nothing a rollback or a recording sees.
 *
 * Kept in the save folder, by each achievement's id (an id is never renamed; the list's order is
 * the pack's, the file's does not matter):
 *   the PC     mods/achievements/achievements.json
 *              { "format": "openswos-achievements", "version": 1, "unlocked": [ "header", ... ],
 *                "new": [ ... ] }   -- new: unlocked since the list was last seen (NEW in it)
 *   the Amiga  save/achievements_ACHIEVE.BIN (no JSON there, docs/DATA_BSON.md): "OSWACHV", a
 *              version byte (1), a count byte, then each unlocked one's id in 16 bytes, 0-padded;
 *              then a count byte and the NEW ones' ids the same way (an older build stops before).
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

#include "achievements_art.inc"

/* in the art pack's order (manifest.json: its badges, its pages) */
enum {
    A_FIRST_GOAL, A_HEADER, A_SENT_OFF, A_HAT_TRICK, A_CORNER, A_TEN_GOALS, A_MINUTE_90, A_EXTRA_TIME,
    A_POSSESSION, A_FREE_KICK, A_PENALTY, A_BOOKED, kCount
};

static const struct {
    const char *id;         /* the saves' name for it: never changed (at most 16 letters) */
    const char *name;       /* the screens' (at most 27: the list's row) */
    const char *how;        /* the list's second line (at most 32) */
} kAch[kCount] = {
    [A_FIRST_GOAL] = { "first-goal",    "OFF THE MARK",         "SCORE YOUR FIRST GOAL" },
    [A_HEADER]     = { "header",        "BULLET HEADER",        "SCORE WITH A HEADER" },
    [A_SENT_OFF]   = { "sent-off",      "EARLY BATH",           "GET SENT OFF IN A MATCH" },
    [A_HAT_TRICK]  = { "hat-trick",     "MATCH BALL",           "ONE PLAYER SCORES 3 IN A MATCH" },
    [A_CORNER]     = { "corner",        "FROM THE FLAG",        "SCORE WITHIN 5 SECS OF A CORNER" },
    [A_TEN_GOALS]  = { "ten-goals",     "DOUBLE FIGURES",       "SCORE 10 GOALS IN ONE MATCH" },
    [A_MINUTE_90]  = { "minute-90",     "LAST GASP",            "SCORE IN THE 90TH MINUTE" },
    [A_EXTRA_TIME] = { "extra-time",    "EXTRA TIME HERO",      "SCORE A GOAL IN EXTRA TIME" },
    [A_POSSESSION] = { "possession-75", "KEEP BALL",            "HAVE 75% OF THE BALL IN A MATCH" },
    [A_FREE_KICK]  = { "free-kick",     "DEAD BALL SPECIALIST", "SCORE WITHIN 5 SECS OF FREE KICK" },
    [A_PENALTY]    = { "penalty",       "COOL FROM THE SPOT",   "SCORE A PENALTY IN A MATCH" },
    [A_BOOKED]     = { "booked",        "IN THE BOOK",          "GET A YELLOW CARD" },
};

enum { kSetPieceSeconds = 5, kTenGoals = 10, kPossessionPct = 75, kMinute90 = 89 };

static uint8_t s_done[kCount];          /* unlocked (kept) */
static uint8_t s_new[kCount];           /* unlocked since the list was last seen (kept): NEW in it */
static uint8_t s_fresh[kCount];         /* unlocked in the match just played: told after it */
static int32_t s_read;                  /* the file read */
static int8_t  s_goals[2][16];          /* this match's goals by each team's players (a hat-trick) */
static uint8_t s_extraTime;             /* this match is in extra time */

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
    for (int32_t i = 0; i < 64; i++) {     /* (unlocked, not seen in the list yet) */
        char q[32], id[24];
        snprintf(q, sizeof q, "$.new[%d]", (int)i);
        if (mjson_get_string(json, (int)size, q, id, (int)sizeof id) < 0)
            break;
        const int32_t k = find(id);
        if (k >= 0 && s_done[k])
            s_new[k] = 1;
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
    n += snprintf(buf + n, sizeof buf - (size_t)n, " ],\n \"new\": [");
    written = 0;
    for (int32_t i = 0; i < kCount; i++)
        if (s_new[i])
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
    if (size >= 9 && memcmp(p, "OSWACHV", 7) == 0 && p[7] == 1) {
        uint32_t at = 9;
        for (uint32_t i = 0; i < p[8] && at + kIdLen <= size; i++, at += kIdLen) {
            char id[kIdLen + 1];
            memcpy(id, p + at, kIdLen);
            id[kIdLen] = 0;
            const int32_t k = find(id);
            if (k >= 0)
                s_done[k] = 1;
        }
        /* then (a later section: an older build reads up to here) the NEW ones: a count, their ids */
        if (at < size) {
            const uint32_t n = p[at++];
            for (uint32_t i = 0; i < n && at + kIdLen <= size; i++, at += kIdLen) {
                char id[kIdLen + 1];
                memcpy(id, p + at, kIdLen);
                id[kIdLen] = 0;
                const int32_t k = find(id);
                if (k >= 0 && s_done[k])
                    s_new[k] = 1;
            }
        }
    }
    free((void *)p);
}

static void save(void)
{
    static uint8_t buf[9 + kCount * kIdLen + 1 + kCount * kIdLen];
    uint32_t count = 0, fresh = 0, at;
    memset(buf, 0, sizeof buf);
    memcpy(buf, "OSWACHV", 7);
    buf[7] = 1;
    for (int32_t i = 0; i < kCount; i++)
        if (s_done[i])
            memcpy(buf + 9 + count++ * kIdLen, kAch[i].id, strlen(kAch[i].id));
    buf[8] = (uint8_t)count;
    at = 9 + count * kIdLen;
    for (int32_t i = 0; i < kCount; i++)
        if (s_new[i])
            memcpy(buf + at + 1 + fresh++ * kIdLen, kAch[i].id, strlen(kAch[i].id));
    buf[at] = (uint8_t)fresh;
    if (ModApi_SaveFile(SLUG, "ACHIEVE.BIN", buf, at + 1 + fresh * kIdLen) != 0)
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
    s_done[k] = s_fresh[k] = s_new[k] = 1;
    s_flashAt = ModApi_Ticks();
    s_flashing = 1;
    fprintf(stderr, "[achievements] unlocked %s minute %d\n", kAch[k].id, (int)ModApi_MatchMinute());
}

/* ten goals: by the score (a goal's event may come before the score has it: the next goal, or
 * the final whistle, sees it then) */
static void check_score(void)
{
    int16_t g[2] = { 0, 0 };
    ModApi_Score(g);
    for (int32_t t = 0; t < 2; t++)
        if (g[t] >= kTenGoals && counts(t))
            unlock(A_TEN_GOALS);
}

static void match_start(void)
{
    memset(s_goals, 0, sizeof s_goals);
    s_extraTime = 0;
    s_flashing = 0;
    load();
}

static void match_event(const ModMatchEvent *e)
{
    if (e->kind == MODEVENT_EXTRA_TIME)
        s_extraTime = 1;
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
        if (s_extraTime || e->minute > 90)  /* (a match begun in extra time has no EXTRA_TIME event) */
            unlock(A_EXTRA_TIME);
        else if (e->minute >= kMinute90)    /* (the clock's 89: the 90th minute; 90 still its end) */
            unlock(A_MINUTE_90);
        check_score();
        ModSetPiece sp;
        const uint32_t fps = (uint32_t)ModApi_FrameRate();
        if (getenv("SWOS_ACHIEVEMENTS_TEST")) {
            const int32_t have = ModApi_LastSetPiece(&sp);
            fprintf(stderr, "[achievements] goal kind %d team %d player %d header %d minute %d%s; set piece %d team %d %u frames ago (%u a second)\n",
                    (int)e->kind, (int)e->team, (int)e->player, (int)(e->arg & MODGOAL_HEADER), (int)e->minute,
                    s_extraTime ? " (extra time)" : "", have ? (int)sp.kind : 0, have ? (int)sp.team : -1,
                    have ? (unsigned)(e->frame - sp.frame) : 0u, (unsigned)fps);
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
    if (ModApi_OfflineMatch() && !ModApi_TrainingMatch()) {
        check_score();
        for (int32_t t = 0; t < 2; t++) {
            const int32_t pct = ModApi_Possession(t);
            if (getenv("SWOS_ACHIEVEMENTS_TEST"))
                fprintf(stderr, "[achievements] possession team %d: %d%%\n", (int)t, (int)pct);
            if (pct >= kPossessionPct && counts(t))
                unlock(A_POSSESSION);
        }
    }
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
        /* no box when the main menu marks the NEW ones (SWOS United's menus2020: a star on its
         * ACHIEVEMENTS button -- the user, 2026-12-01) */
        if (ModApi_CallService("achievements-star", "on", "{}", NULL, 0) == 0)
            continue;
        char text[48];
        snprintf(text, sizeof text, "ACHIEVEMENT: %s", kAch[i].name);
        ModApi_ShowError(text);
#endif
    }
}

/* ---- EDIT -> ACHIEVEMENTS: the art pack's list, five a page (manifest.json's layout) ----
 * The page is drawn in the pack's colours into a 336 x 272 picture -- the menu's: the pack's
 * 320 x 256 in the middle, its background colour round it -- and painted into the menus' backdrop,
 * so the menu shows it with no drawing a frame. The menu (achievementsMenu.json) has only its two
 * buttons, NEXT PAGE and EXIT, over the ones painted there: the game draws the cursor's frame. */

enum {
    kMenuW = 336, kMenuH = 272,
    kArtW = 320, kArtH = 256,
    kArtX = (kMenuW - kArtW) / 2, kArtY = (kMenuH - kArtH) / 2,
    kClear = 16,                        /* a pixel of the page that shows the backdrop (the art's 0) */
    kPerPage = 5,
    kPages = (kCount + kPerPage - 1) / kPerPage,
    /* manifest.json's layout_list_screen */
    kRowX = 8, kRowY = 36, kRowStep = 36,
    kIconDx = 1, kIconDy = 1, kNameDx = 40, kNameDy = 4, kHowDx = 40, kHowDy = 22,
    kNameMax = 27, kHowMax = 32,
    kCountX = 10, kCountY = 222, kPageX = 10, kPageY = 240,
    kNextX0 = 162, kNextY0 = 236, kNextX1 = 233, kNextY1 = 250,
    /* PREV PAGE (not in the pack): NEXT PAGE's button again, the same gap left of it -- its frame
     * colour 9, its fill 10, its bold white text 5, 4 in from its corner */
    kPrevX0 = kNextX0 - (kNextX1 - kNextX0 + 1) - 4, kButtonTextDx = 5, kButtonTextDy = 4,
};
enum { M_nextPage = 0, M_exit, M_prevPage };

static uint8_t *s_pic;                  /* the page being shown, kMenuW x kMenuH palette indices */
static int32_t  s_page;

static void pic_set(int32_t x, int32_t y, uint8_t v)
{
    x += kArtX;
    y += kArtY;
    if (x >= 0 && y >= 0 && x < kMenuW && y < kMenuH)
        s_pic[y * kMenuW + x] = v;
}

/* runs of the art (achievements_art.inc: a byte each, (length - 1) << 4 | colour) as a w x h
 * picture at x, y of the pack's screen; 0 clear, and colour `alsoClear` (-1 none) */
static void pic_blit(const uint8_t *run, int32_t w, int32_t h, int32_t x, int32_t y, int32_t alsoClear)
{
    int32_t i = 0, j = 0;
    while (j < h) {
        const uint8_t v = (uint8_t)(*run & 15);
        int32_t n = (*run++ >> 4) + 1;
        while (n--) {
            if (v && v != alsoClear)
                pic_set(x + i, y + j, v);
            if (++i == w) {
                i = 0;
                j++;
            }
        }
    }
}

/* the pack's font: a shadow in colour 1 at +1, +1, then the text */
static void pic_text(int32_t x, int32_t y, const char *s, int32_t max, uint8_t colour, int32_t bold)
{
    const uint8_t *font = bold ? kArtFontBold : kArtFont;
    const int32_t adv = bold ? kArtAdvanceBold : kArtAdvance;
    for (int32_t pass = 0; pass < 2; pass++) {
        const int32_t d = pass ? 0 : 1;
        int32_t cx = x;
        for (int32_t n = 0; s[n] && n < max; n++, cx += adv) {
            const char *at = strchr(kArtChars, s[n]);
            if (!at || !s[n])
                continue;
            const uint8_t *g = font + (at - kArtChars) * kArtGlyphH;
            for (int32_t r = 0; r < kArtGlyphH; r++)
                for (int32_t b = 0; b < 8; b++)
                    if (g[r] & (0x80 >> b))
                        pic_set(cx + b + d, y + r + d, pass ? colour : kArtShadow);
        }
    }
}

static void page_paint(void)
{
    char line[32];
    int32_t done = 0;
    if (!s_pic)
        return;
    load();
    memset(s_pic, kClear, (size_t)kMenuW * kMenuH);
    pic_blit(kArtBackground, kArtW, kArtH, 0, 0, -1);      /* (its 0 clear: the game's backdrop) */
    /* the order: the NEW ones first (so the first page shows them), then the unlocked, then the
     * locked, each in the pack's order */
    int32_t order[kCount], n = 0;
    for (int32_t pass = 0; pass < 3; pass++)
        for (int32_t k = 0; k < kCount; k++)
            if ((pass == 0 && s_new[k]) || (pass == 1 && s_done[k] && !s_new[k]) || (pass == 2 && !s_done[k]))
                order[n++] = k;
    for (int32_t slot = 0; slot < kPerPage; slot++) {
        const int32_t at = s_page * kPerPage + slot;
        if (at >= kCount)
            break;
        const int32_t k = order[at], x = kRowX, y = kRowY + kRowStep * slot, on = s_done[k], fresh = on && s_new[k];
        pic_blit(fresh ? kArtRowNew : on ? kArtRowOn : kArtRowOff, kArtRowW, kArtRowH, x, y, -1);
        pic_blit(kArtIcons + kArtIconAt[2 * k + (on ? 0 : 1)], kArtIcon, kArtIcon,
                 x + kIconDx, y + kIconDy, -1);
        pic_text(x + kNameDx, y + kNameDy, kAch[k].name, kNameMax,
                 fresh ? kArtNameNew : on ? kArtNameOn : kArtNameOff, 1);
        pic_text(x + kHowDx, y + kHowDy, kAch[k].how, kHowMax, fresh ? kArtHowNew : on ? kArtHowOn : kArtHowOff, 0);
    }
    for (int32_t i = 0; i < kCount; i++)
        done += s_done[i];
    snprintf(line, sizeof line, "UNLOCKED %d/%d", (int)done, (int)kCount);
    pic_text(kCountX, kCountY, line, 31, kArtCountColour, 1);
    if (kPages > 1) {
        snprintf(line, sizeof line, "PAGE %d/%d", (int)s_page + 1, (int)kPages);
        pic_text(kPageX, kPageY, line, 31, kArtPageColour, 0);
        for (int32_t y = kNextY0; y <= kNextY1; y++)
            for (int32_t x = kPrevX0; x <= kPrevX0 + kNextX1 - kNextX0; x++)
                pic_set(x, y, (uint8_t)(y == kNextY0 || y == kNextY1 || x == kPrevX0 ||
                                        x == kPrevX0 + kNextX1 - kNextX0 ? kArtButtonFrame : kArtButtonFill));
        pic_text(kPrevX0 + kButtonTextDx, kNextY0 + kButtonTextDy, "PREV PAGE", 31, 2, 1);
    } else {    /* one page: no NEXT PAGE, no page number (the backdrop over the button) */
        for (int32_t y = kNextY0; y <= kNextY1; y++)
            for (int32_t x = kNextX0; x <= kNextX1; x++)
                pic_set(x, y, kClear);
    }
    /* (the art is in the menus' own colours: index n is menu colour n) */
    for (int32_t i = 0; i < kMenuW * kMenuH; i++)
        if (s_pic[i] == kClear)
            s_pic[i] = 0xFF;
    ModApi_MenuBackdropPixels(0, 0, kMenuW, kMenuH, s_pic);
}

static void list_init(void)
{
    ModApi_MenuVisible(M_nextPage, kPages > 1);
    ModApi_MenuVisible(M_prevPage, kPages > 1);
    ModApi_MenuNav4(M_prevPage, -1, M_nextPage, -1, -1);
    ModApi_MenuNav4(M_nextPage, M_prevPage, M_exit, -1, -1);
    ModApi_MenuNav4(M_exit, kPages > 1 ? M_nextPage : -1, -1, -1, -1);
    page_paint();
}

static void list_next(void)
{
    s_page = (s_page + 1) % kPages;
    page_paint();
}

/* PREV PAGE: the page before, from the first the last (as NEXT PAGE wraps) */
static void list_prev(void)
{
    s_page = (s_page + kPages - 1) % kPages;
    page_paint();
}

static void list_exit(void) { SetExitMenuFlag(); }

/* each redraw (SWOS_ACHIEVEMENTS_TEST_LIST, the PC: a page every 40 frames, then the game quits) */
static void list_draw(void)
{
#ifdef SWOS_SDL_BUILD
    static int32_t frames;
    if (getenv("SWOS_ACHIEVEMENTS_TEST_LIST") && ++frames % 40 == 0) {
        if (frames / 40 >= kPages) {
            fflush(stderr);
            exit(0);
        }
        list_next();
    }
#endif
}

/* The list: the backdrop kept and painted, the menu shown, the backdrop given back. */
static void list_show(void)
{
    s_page = 0;
    s_pic = (uint8_t *)malloc((size_t)kMenuW * kMenuH);
    if (!s_pic || ModApi_MenuBackdropBegin(0, 0, NULL) < 0) {   /* (no colours lent: the menus' own) */
        free(s_pic);
        s_pic = NULL;
        ModApi_ShowError("NO MEMORY FOR THE ACHIEVEMENTS");
        return;
    }
    ModApi_ShowMenu(SLUG "/achievementsMenu");
    ModApi_MenuBackdropEnd();
    free(s_pic);
    s_pic = NULL;
    /* seen: NEW no more (kept, so the next look at the list says so) */
    int32_t seen = 0;
    for (int32_t k = 0; k < kCount; k++) {
        seen |= s_new[k];
        s_new[k] = 0;
    }
    if (seen)
        save();
}

/* The "achievements" service: "open" shows the list (menus2020's EDIT -> ACHIEVEMENTS). */
static int32_t service(const char *method, const char *args, char *out, uint32_t cap)
{
    (void)args;
    if (out && cap)
        out[0] = 0;
    if (strcmp(method, "available") == 0)  /* (the mod is on: menus2020 shows its row) */
        return 0;
    if (strcmp(method, "open") == 0) {
        list_show();
        return 0;
    }
    if (strcmp(method, "new") == 0) {   /* how many are NEW (unlocked, the list not seen since): the
                                         * main menu's star on ACHIEVEMENTS (menus2020, the Amiga) */
        int32_t n = 0;
        load();
        for (int32_t k = 0; k < kCount; k++)
            n += s_new[k] ? 1 : 0;
        if (out && cap)
            snprintf(out, cap, "%d", (int)n);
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
 * controls, fire tapped by test_frame), every third one a card is a red, every fifth one goes to
 * extra time. The original books only a team with a human controller, which here never fouls:
 * BOOKED and SENT OFF need a build with the tweaks (make SWOS_TWEAKS=1) and [tweaks] cpu_cards =
 * true in the run's SWOS.ini. Each goal is logged with the last set piece and how long ago it was
 * taken, each match's possession at its end. Then ACHIEVEMENTS TEST PASS (all of them) or FAIL and
 * those missing, and the game quits. Runs against the save folder the run is given: a USERPROFILE
 * of its own, never the player's. SWOS_ACHIEVEMENTS_TEST_LIST=<page>: instead, the list shown from
 * that page (1..) with the unlocked ones of SWOS_ACHIEVEMENTS_TEST_DONE (a bit an achievement, in
 * the list's order), turning a page every 40 frames, then the game quits -- to look at, with
 * SWOS_SCREENSHOT_INTERVAL. */
static void test_menu(void)
{
    static int32_t ran;
    const char *env = getenv("SWOS_ACHIEVEMENTS_TEST");
    const char *list = getenv("SWOS_ACHIEVEMENTS_TEST_LIST");
    if (ran || (!env && !list) || !ModApi_IsMainMenu())
        return;
    ran = 1;
    if (list) {
        const char *bits = getenv("SWOS_ACHIEVEMENTS_TEST_DONE");
        const uint32_t done = bits ? (uint32_t)strtoul(bits, NULL, 0) : 0;
        s_read = 1;
        for (int32_t i = 0; i < kCount; i++)
            s_done[i] = (uint8_t)((done >> i) & 1);
        const char *nb = getenv("SWOS_ACHIEVEMENTS_TEST_NEW");
        const uint32_t fresh = nb ? (uint32_t)strtoul(nb, NULL, 0) : 0;
        for (int32_t i = 0; i < kCount; i++)
            s_new[i] = (uint8_t)(s_done[i] && ((fresh >> i) & 1));
        s_page = (atoi(list) + kPages - 1) % kPages;  /* (list_init paints s_page) */
        s_pic = (uint8_t *)malloc((size_t)kMenuW * kMenuH);
        ModApi_MenuBackdropBegin(0, 0, NULL);
        ModApi_ShowMenu(SLUG "/achievementsMenu");
        ModApi_MenuBackdropEnd();
        free(s_pic);
        s_pic = NULL;
        return;
    }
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
        setup.extraTime = (uint8_t)(m % 5 == 4);      /* (begun in extra time: its first minute) */
        if (setup.extraTime)
            setup.minute = 91;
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
        fprintf(stderr, "[achievements] test match %d: %04x v %04x%s%s\n", (int)m + 1, (unsigned)setup.team[0],
                (unsigned)setup.team[1], kFrom[m % 4], setup.extraTime ? " (extra time)" : "");
        if (ModApi_PlayMatch(SLUG, &setup, &r) != 0)
            fprintf(stderr, "[achievements] test match %d did not start\n", (int)m + 1);
        match_left();
    }
    int32_t missing = 0;
    char miss[256] = "";
    for (int32_t i = 0; i < kCount; i++)
        if (!s_done[i]) {
            missing++;
            strncat(miss, " ", sizeof miss - strlen(miss) - 1);
            strncat(miss, kAch[i].id, sizeof miss - strlen(miss) - 1);
        }
    fprintf(stdout, "ACHIEVEMENTS TEST %s after %d matches%s%s\n", missing ? "FAIL" : "PASS", (int)m,
            missing ? ", missing:" : "", miss);
    fflush(stdout);
    fflush(stderr);
    exit(missing ? 1 : 0);
}
#endif

static void init(void)
{
    static const ModHandler kHandlers[] = {
        { "listInit", list_init }, { "listDraw", list_draw }, { "listNext", list_next }, { "listPrev", list_prev }, { "listExit", list_exit },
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
