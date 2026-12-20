/*
 * Results and prizes for Peak to Peak.
 *
 * The game would save them as results for the first course, so this puts that course's records back. It
 * also stops a win from counting as beating Ninja Land, which plays the ending.
 */
#include "race_results.h"

#include "course_setup.h"
#include "courses.h"
#include "modding.h"

#include "game/engine/callback_task_scheduler.h"
#include "game/race/player/race_player_input.h"
#include "game/race/race_state.h"
#include "game/save_data.h"

#define PRIZES_PER_COURSE 4
/* The game keeps the prize in a number that only goes up to 32767. */
#define MAX_PRIZE 30000
#define RANK_LAST 3

#define SCORE_COUNT (sizeof(gGameSaveDataBuffer[0].highScores) / sizeof(s32))

/* Copied from snowboardkids-decomp/src/race/ui/race_ui_effects.c, which does not share it. */
typedef struct {
    u8 pad0[0x18];
    s16 alpha;
    s16 timer;
    s16 prizeAmount;
} RaceUiPrizePayoutActor;

/* Four prizes for each course id. The game splits this table over two names, but it is stored as one. */
extern s16 gRacePrizeAmountsByCourseAndRank[];
extern u8 gPendingEndingCreditsFlow;

static u8 saved_placements[sizeof(gGameSaveDataBuffer[0].cupPlacements)];
static s32 saved_scores[SCORE_COUNT];
static u8 saved_unlock_flags;

static RaceUiPrizePayoutActor* starting_payout;
static s32 best_score;

s32 race_results_prize(s32 rank) {
    s32 total = 0;
    s32 i;

    for (i = 0; i < course_setup_length(); i++) {
        total += gRacePrizeAmountsByCourseAndRank[course_setup_course(i) * PRIZES_PER_COURSE + rank];
    }
    return total < MAX_PRIZE ? total : MAX_PRIZE;
}

s32 race_results_best_score(void) {
    return best_score;
}

RECOMP_HOOK("updateRaceResultsFlow") void before_results(void) {
    GameSaveData* save = &gGameSaveDataBuffer[0];
    u32 i;

    for (i = 0; i < sizeof(saved_placements); i++) {
        saved_placements[i] = save->cupPlacements[i];
    }
    for (i = 0; i < SCORE_COUNT; i++) {
        saved_scores[i] = save->highScores[i];
    }
    saved_unlock_flags = save->extraCourseUnlockFlags;
}

RECOMP_HOOK_RETURN("updateRaceResultsFlow") void after_results(void) {
    GameSaveData* save = &gGameSaveDataBuffer[0];
    u32 i;

    if (!courses_are_active()) {
        return;
    }
    for (i = 0; i < sizeof(saved_placements); i++) {
        save->cupPlacements[i] = saved_placements[i];
    }
    for (i = 0; i < SCORE_COUNT; i++) {
        save->highScores[i] = saved_scores[i];
    }
    save->extraCourseUnlockFlags = saved_unlock_flags;
    gPendingEndingCreditsFlow = 0;
}

RECOMP_HOOK("initRaceUiPrizePayout") void before_init_payout(RaceUiPrizePayoutActor* payout) {
    starting_payout = payout;
}

/* Runs once, when the prize money appears after a one-player race. */
RECOMP_HOOK_RETURN("initRaceUiPrizePayout") void after_init_payout(void) {
    s32 rank = gRacePlayers[0].rankIndex;

    if (!courses_are_active()) {
        return;
    }
    starting_payout->prizeAmount = race_results_prize(rank);
    if (rank != RANK_LAST && gRacePlayers[0].cumulativeRaceScore > best_score) {
        best_score = gRacePlayers[0].cumulativeRaceScore;
    }
}
