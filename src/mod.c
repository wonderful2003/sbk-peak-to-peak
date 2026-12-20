#include "modding.h"

#include "game/engine/callback_task_scheduler.h"
#include "game/math/fixed_point_math.h"
#include "game/math/spatial_math.h"
#include "game/race/course/race_course_effects.h"
#include "game/race/player/race_player_input.h"
#include "game/race/race_state.h"

/* Entry in gRacePlayerMode07StateHandlers: updateRacePlayerMode07SpiralExit. */
#define LIFT_STATE_EXIT_AT_TOP 7

/* Set by tryStartRacePlayerCourseObjectMode. Other players must wait while it is set. */
#define PLAYER_FLAG_OCCUPYING_LIFT 0x20

extern u8 gTrainingCourseLesson;

/* Only normal races change. Training, demos, skill games and time attack keep their lifts. */
static s32 is_lift_removed(void) {
    return gRaceSplitscreenMode == 0 && gTrainingCourseLesson == 0 && gRaceDemoPlaybackEnabled == 0 &&
           gRaceCourseIndex.signedValue != RACE_COURSE_NINJA_LAND;
}

/*
 * Runs before the game's lift state machine. The moment a player would board, jump to its last
 * state, which puts them at the top of the course and adds the lap.
 */
RECOMP_HOOK("dispatchRacePlayerMode07CourseObject") void before_lift_update(RacePlayer* player) {
    if (is_lift_removed() && player->updateState < LIFT_STATE_EXIT_AT_TOP) {
        player->updateState = LIFT_STATE_EXIT_AT_TOP;
        player->updateTimer = 0;
        player->stateFlags &= ~PLAYER_FLAG_OCCUPYING_LIFT;
    }
}

/* The lift chair seen flying away at the top. Same as the original, except for the early removal. */
RECOMP_PATCH void initSpiralCourseObject(RaceMovingCourseObjectEffect* chair) {
    RaceCourseStartEntry* course = &gRaceCourseStartEntries[gRaceCourseIndex.signedValue];
    s16* rotation = chair->movementTransform.rotation;

    if (is_lift_removed()) {
        removeCallbackTask(chair);
        return;
    }

    chair->timer = 0x28;
    chair->yaw = course->spiralCourseObjectAngle;
    chair->velocity.x = -0x200000;
    chair->velocity.z = 0x400000;
    makeFixedRotationY(rotation, chair->yaw);
    transformVec3iByFixedMatrix(rotation, &chair->velocity, &chair->position);
    chair->velocity.x = 0;
    chair->velocity.z = -0x20000;
    chair->position.x += course->spiralOrigin.x;
    chair->position.y += course->spiralOrigin.y + 0x40000;
    chair->position.z += course->spiralOrigin.z;
    setCallbackTaskCallback(chair, (CallbackTaskCallback)updateSpiralCourseObjectLaunch);
    updateSpiralCourseObjectLaunch(chair);
}
