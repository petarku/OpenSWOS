/* challenge_cup.h -- choose a club or nation and face six random opponents from
 * the active world's precomputed strength groups (docs/CHALLENGE_CUP.md).
 *
 * PRESET COMPETITION -> CHALLENGE CUP (beside historic competitions).
 * Six rounds, a cup tie each: extra time, then penalties, on a draw; a defeat ends the run.
 * Both targets. */
#ifndef CHALLENGE_CUP_H
#define CHALLENGE_CUP_H

#include "swos_types.h"

#define CHALLENGE_CUP_ROUNDS 6
#define GAME_TYPE_CHALLENGE_CUP 5
#define CHALLENGE_CUP_EXTENSION 0x2E434843u /* .CHC */

/* Standard competition menu dispatch (CONTINUE / SAVE / LOAD). */
void ChallengeCup_Continue(void);
int16_t ChallengeCup_Save(uint8_t *filename);
int16_t ChallengeCup_Load(uint8_t *filename);

/* The historic internal Specials_* names are kept for the packed menu registry.
 * The user-facing name is CHALLENGE CUP in every world. */
void    Specials_Request(void);
int32_t Specials_TakeRequest(void);
/* The SPECIALS screen and whatever is picked on it, until its EXIT (1: back to the world
 * list) or returning to main with a run / quitting (0). */
int32_t Specials_Show(void);

/* The match hooks. TakeMatchRules: InitAndPlayGame, after it has cleared the tie rules --
 * names the match and makes it a cup tie. BeginMatch: at kick-off, beside the training
 * modes' latches. FinalWhistle: EndOfGame. InMatch: the friendly's REPLAY / EXIT menu is
 * not offered (a round is played once). */
void    ChallengeCup_TakeMatchRules(void);
void    ChallengeCup_BeginMatch(void);
void    ChallengeCup_FinalWhistle(uint16_t goals1, uint16_t goals2, int32_t winner);
int32_t ChallengeCup_InMatch(void);

#endif /* CHALLENGE_CUP_H */
