/* Challenge Cup's between-match state and portable .CHC files. */
#ifndef CHALLENGE_CUP_SAVE_H
#define CHALLENGE_CUP_SAVE_H

#include "challenge_cup.h"
#include "game_types.h"

#define CHALLENGE_CUP_SLOTS (CHALLENGE_CUP_ROUNDS + 1)
enum { RESULT_NONE, RESULT_WON, RESULT_LOST, RESULT_LEFT };
typedef struct {
    int32_t cup, bonus, bonusBuilt;
    TeamFileEx underdog;
    TeamFileEx opponent[CHALLENGE_CUP_SLOTS];
    int32_t round, out;
    int8_t result[CHALLENGE_CUP_SLOTS], skipped[CHALLENGE_CUP_SLOTS];
    uint16_t goals[CHALLENGE_CUP_SLOTS][2];
} ChallengeCupRun;

/* 0: success; 1: invalid/unreadable file; 2: another world. Read commits only
 * after the entire file has been checked, leaving the caller's run on failure. */
int32_t ChallengeSave_Write(const uint8_t *name, const ChallengeCupRun *run);
int32_t ChallengeSave_Read(const uint8_t *name, ChallengeCupRun *run);

#endif
