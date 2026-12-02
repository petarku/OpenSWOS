/*
 * career_run.h -- a career played through by the game itself, switched on from a debugger.
 *
 * For the test harness, on BOTH targets: driving a career season through gdb costs a
 * round trip to the debugger for every button (FS-UAE: ~0.85 s a press, 141 results in
 * 300 s, 2026-11-09). Here the game presses its own buttons, once a menu pass, and the
 * harness only starts it and waits:
 *
 *   set var gCareerRunSeasons = 1      in a career, on any of its menus
 *   break CareerRun_Stopped            the game calls it when the run ends
 *   continue
 *   print gCareerRunState              CAREER_RUN_DONE: on the NEXT season's career screen
 *
 * The policy is the career autopilot's (src/career_autopilot.c, the golden career test)
 * without what makes that one a test rig -- no fixed seeds or clock, no saves, no exit --
 * and the career club stays the player's: its matches go by VIEW RESULT on the squad
 * screen, as a player in a hurry would take them. Nothing here runs while
 * gCareerRunSeasons is 0, which is all a player's game ever has.
 */
#ifndef CAREER_RUN_H
#define CAREER_RUN_H

#include "swos_types.h"

#define CAREER_RUN_IDLE     0
#define CAREER_RUN_RUNNING  1
#define CAREER_RUN_DONE     2   /* the seasons asked for are played, CONTINUE CAREER pressed */
#define CAREER_RUN_OVER     3   /* sacked, and no job offers: the career is over */
#define CAREER_RUN_LEFT     4   /* the main menu is up: not in a career (any more) */

extern volatile int32_t gCareerRunSeasons;   /* write: seasons to play; counts down to 0 */
extern volatile int32_t gCareerRunState;     /* read: CAREER_RUN_* */
extern volatile int32_t gCareerRunEnds;      /* read: season ends reached since it was started */
extern volatile int32_t gCareerRunPasses;    /* read: menu passes it has driven (it is alive) */
extern volatile int32_t gCareerRunSackings;  /* read: times the manager was sacked on the way (a job offer taken) */

/* 1 while a run is on and not asked to show itself (gCareerRunShow): the menus' paint
 * primitives and WaitForVSync return at once. Painting was 39 of 40 samples of a run on the
 * A1200 (2026-11-10); the handlers and their before-draw callbacks, where a season's logic
 * is, still run. The menu is painted again when the run stops. */
extern volatile int32_t gCareerRunQuiet;
extern volatile int32_t gCareerRunShow;      /* write 1 before starting: paint as usual, to watch */
/* Write 1 before starting: stop ON the last season's end-of-season screen, CONTINUE CAREER not
 * pressed -- the one place a job offer can be ACCEPTED (during a season it can only be
 * considered), so where a test of a job offer has to be handed the game. */
extern volatile int32_t gCareerRunStopAtEnd;
/* Write 1 (with gCareerRunSeasons = 1) before starting: play no season, only go on from the
 * end-of-season screen -- CONTINUE CAREER, every competition's results and tables, the
 * memos -- to the next season's own screen. After a job offer was accepted there, say. */
extern volatile int32_t gCareerRunRollover;
extern volatile int32_t gCareerRunCallups;   /* read: national players it called up (a national coach's squad short of 20) */

/* 1 while a run is on. The chairman sacks nobody then (career_status.c): a run is there to
 * play its seasons out with the club it started with, and results taken by VIEW RESULT got
 * the manager sacked in mid-season (2026-11-09). */
int32_t CareerRun_Active(void);

/* menu_system.c, once per menu pass, after the controls are read. */
void CareerRun_Tick(void);

#endif
