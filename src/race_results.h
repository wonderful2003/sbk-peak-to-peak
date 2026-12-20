#ifndef RACE_RESULTS_H
#define RACE_RESULTS_H

#include "common.h"

/* The prize for finishing Peak to Peak, with the courses chosen now. Rank 0 is first place. */
s32 race_results_prize(s32 rank);

/* The best Peak to Peak score since the game was opened. */
s32 race_results_best_score(void);

#endif
