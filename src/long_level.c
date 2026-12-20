/*
 * Joins the courses into one long level.
 *
 * Every racer has their own current course. The game only has one, so it is swapped to the right
 * course while each racer, object or view is being handled, then swapped back.
 */
#include "long_level.h"

#include "modding.h"

#include "course_banner.h"
#include "course_music.h"
#include "courses.h"
#include "scenery_memory.h"

#include "game/engine/callback_task_scheduler.h"
#include "game/engine/render_callback.h"
#include "game/engine/system_render.h"
#include "game/engine/system_runtime.h"
#include "game/engine/viewport_manager.h"
#include "game/math/fixed_point_math.h"
#include "game/math/spatial_math.h"
#include "game/race/camera/race_camera.h"
#include "game/race/course/race_course_effects.h"
#include "game/race/items/race_item_effects.h"
#include "game/race/player/race_player_input.h"
#include "game/race/race_state.h"
#include "game/race/scene/race_scene_setup.h"

#define LEVEL_LENGTH 9
#define LAST_STAGE (LEVEL_LENGTH - 1)
#define NO_COURSE -1

/* Entry in gRacePlayerMode07StateHandlers: updateRacePlayerMode07SpiralExit. */
#define LIFT_STATE_EXIT_AT_TOP 7
/* The state before it: updateRacePlayerMode07LaunchRampClimb. */
#define LIFT_STATE_CLIMB 6
#define PLAYER_MODE_LIFT 7

#define TASK_COUNT 216
/* HUD prompts such as "final lap". They belong to a view, not to a course. */
#define TASK_TYPE_PROMPT 6
#define TASK_TYPE_OBJECT 0
#define TASK_TYPE_PARTICLE 5
/* Object slots that particles may not borrow, so there is room for items and the next course. */
#define RESERVED_OBJECT_SLOTS 40

/* Set in gMenuFlowState to open the lift gate. */
#define FLOW_OPEN_GATE 4

#define PLAYER_FLAG_FINISHED 0x40
#define PLAYER_FLAG_INTANGIBLE 0x1000

/* Larger than any progress value within one course. */
#define STAGE_PROGRESS 0x10000

/*
 * The game works this out from how far a view can see: about 46 on most courses, and 129 on Silver
 * Mountain, where the view is shorter.
 */
#define SHORT_VIEW_PERSPECTIVE_NORM 100

/* The distance where fog is complete, from appendFadeOverlayDisplayList. */
#define FOG_END 1000

/* The original limit in runRenderCallbacks. */
#define DISPLAY_LIST_LIMIT 0x14181

#define MAX_CONTEXT_DEPTH 8

extern CallbackTask D_80112898[]; /* All tasks, in one array. */
extern CallbackTask* gFreeCallbackTaskPool[];
extern u16 gFreeCallbackTaskCount;
extern u16 gFreeCallbackTaskType0Count;
extern u16 gFreeCallbackTaskType5Count;
extern CallbackTask* gCallbackTaskActiveListHead;
extern CallbackTask* gCurrentCallbackTask;
extern RaceCamera* D_801124A0; /* The camera being updated. */
extern Gfx* gRegionAllocPtr;
extern u8 gCurrentViewportIndex;
extern s8 gRacePlayerCount;
extern s16 gRaceLapCount;
extern s32 gMenuFlowState;
extern u8 gFadeColorRed;
extern u8 gFadeColorGreen;
extern u8 gFadeColorBlue;
extern s16 gFadeTimer;

typedef struct {
    u8 red;
    u8 green;
    u8 blue;
    s16 start;
} Fog;

static const u8 course_order[LEVEL_LENGTH] = {
    RACE_COURSE_ROOKIE_MOUNTAIN, RACE_COURSE_BIG_SNOWMAN,      RACE_COURSE_SUNSET_ROCK,
    RACE_COURSE_NIGHT_HIGHWAY,   RACE_COURSE_GRASS_VALLEY,     RACE_COURSE_DIZZY_LAND,
    RACE_COURSE_QUICKSAND_VALLEY, RACE_COURSE_SILVER_MOUNTAIN, RACE_COURSE_NINJA_LAND,
};

/* The level starts on the course picked in the menu. Records are saved for that course. */
static s32 first_course;
static s32 first_course_position;

/* How many courses each racer has completed this lap. */
static s32 player_stage[RACE_PLAYER_COUNT];

/* The course each object was created on, or NO_COURSE for things like the HUD. */
static s8 task_course[TASK_COUNT];

/* Scenery is created when the first racer reaches a course, and removed when the last one leaves. */
static u8 task_is_scenery[TASK_COUNT];
static u8 course_has_scenery[RACE_COURSE_COUNT];
static u8 gate_requested[RACE_COURSE_COUNT];
static s32 creating_scenery;

/* The fog each course sets up along with its scenery. The game calls these the fade colour and timer. */
static Fog course_fog[RACE_COURSE_COUNT];

static s32 adding_scenery_mid_race;

static s32 context_courses[MAX_CONTEXT_DEPTH];
static s32 context_depth;
static s8 real_is_active[RACE_PLAYER_COUNT];

static RacePlayer* arriving_player;
static s8 arriving_player_lap;

static s32 updating_rankings;
static s32 progress_player;
static s32* progress_result;

static s32 course_at_stage(s32 stage) {
    return course_order[(first_course_position + stage) % LEVEL_LENGTH];
}

static s32 player_course(s32 player_index) {
    return course_at_stage(player_stage[player_index]);
}

void long_level_start(void) {
    s32 i;

    first_course = gRaceCourseIndex.signedValue;
    for (i = 0; i < LEVEL_LENGTH; i++) {
        if (course_order[i] == first_course) {
            first_course_position = i;
        }
    }
    for (i = 0; i < RACE_PLAYER_COUNT; i++) {
        player_stage[i] = 0;
    }
    for (i = 0; i < TASK_COUNT; i++) {
        task_course[i] = NO_COURSE;
        task_is_scenery[i] = FALSE;
    }
    for (i = 0; i < RACE_COURSE_COUNT; i++) {
        course_has_scenery[i] = FALSE;
        gate_requested[i] = FALSE;
    }
    creating_scenery = FALSE;
    adding_scenery_mid_race = FALSE;
    scenery_memory_reset();
    context_depth = 0;
    arriving_player = NULL;
    updating_rankings = FALSE;
    course_music_start(first_course);

    /* A lap is now nine courses, so race one lap unless the players chose a number themselves. */
    if (gPlayerCount == 1 || gRaceRecordSettingsEnabled == 0) {
        gRaceLapCount = 1;
    }
}

/*
 * Course contexts. Inside one, the game works on the given course, and racers on other courses are
 * marked inactive so they cannot be hit, targeted, or block the lift.
 */

static void apply_context(void) {
    s32 course = context_courses[context_depth - 1];
    s32 i;

    courses_set_current(course);
    for (i = 0; i < RACE_PLAYER_COUNT; i++) {
        gRacePlayers[i].isActive = player_course(i) == course ? real_is_active[i] : 0;
    }
}

static void enter_course(s32 course) {
    s32 i;

    if (context_depth == 0) {
        for (i = 0; i < RACE_PLAYER_COUNT; i++) {
            real_is_active[i] = gRacePlayers[i].isActive;
        }
    }
    context_courses[context_depth++] = course;
    apply_context();
}

static void leave_course(void) {
    s32 i;

    context_depth--;
    if (context_depth > 0) {
        apply_context();
        return;
    }
    for (i = 0; i < RACE_PLAYER_COUNT; i++) {
        gRacePlayers[i].isActive = real_is_active[i];
    }
    courses_set_current(first_course);
}

/* Racers: physics, AI and surface contact. */

RECOMP_HOOK("updateRacePlayer") void before_update_player(RacePlayer* player) {
    if (courses_are_active()) {
        enter_course(player_course(player->playerIndex));
    }
}

RECOMP_HOOK_RETURN("updateRacePlayer") void after_update_player(void) {
    if (courses_are_active()) {
        leave_course();
    }
}

RECOMP_HOOK("updateRacePlayerPostUpdate") void before_post_update_player(RacePlayer* player) {
    if (courses_are_active()) {
        enter_course(player_course(player->playerIndex));
    }
}

RECOMP_HOOK_RETURN("updateRacePlayerPostUpdate") void after_post_update_player(void) {
    if (courses_are_active()) {
        leave_course();
    }
}

/*
 * The lift. Its last state places the racer at the top of the current course and adds a lap. Moving
 * the racer on just before that makes it the top of the next course instead.
 */
RECOMP_HOOK("dispatchRacePlayerMode07CourseObject") void before_lift_update(RacePlayer* player) {
    s32 stage;

    if (!courses_are_active() || player->updateState != LIFT_STATE_EXIT_AT_TOP || player->updateTimer != 0) {
        return;
    }
    stage = (player_stage[player->playerIndex] + 1) % LEVEL_LENGTH;
    player_stage[player->playerIndex] = stage;
    context_courses[context_depth - 1] = player_course(player->playerIndex);
    apply_context();
    course_banner_show(player->playerIndex);

    if (stage != 0) {
        /* Not a full lap yet. A negative lap also stops the game announcing the final lap. */
        arriving_player = player;
        arriving_player_lap = player->lapDigit;
        player->lapDigit = -100;
    }
}

RECOMP_HOOK_RETURN("dispatchRacePlayerMode07CourseObject") void after_lift_update(void) {
    if (arriving_player != NULL) {
        arriving_player->lapDigit = arriving_player_lap;
        arriving_player = NULL;
    }
    /* The game has one gate signal. Keep it for the gate on this course. */
    if (courses_are_active() && (gMenuFlowState & FLOW_OPEN_GATE)) {
        gMenuFlowState &= ~FLOW_OPEN_GATE;
        gate_requested[gRaceCourseIndex.signedValue] = TRUE;
    }
}

/* Finishes the race at the bottom of the course. Now only on the last course of the last lap. */
RECOMP_PATCH void updateRacePlayerFinalLapStatus(RacePlayer* player) {
    CallbackTask* task;

    if ((player->stateFlags & (PLAYER_FLAG_FINISHED | PLAYER_FLAG_INTANGIBLE)) || player->lapDigit < gRaceLapCount - 1 ||
        player->coursePathIndex != gRaceCourseStartEntries[gRaceCourseIndex.signedValue].pathIndex) {
        return;
    }
    if (courses_are_active() && player_stage[player->playerIndex] != LAST_STAGE) {
        return;
    }
    player->stateFlags |= PLAYER_FLAG_FINISHED;
    if (gRaceCameraModeChangeDisabled == 0 && gRacePlayerHudStatuses[player->playerIndex].active != 0) {
        task = createCallbackTask((CallbackTaskCallback)initFinalLapPrompt, TASK_TYPE_PROMPT, 0x64);
        if (task != NULL) {
            task->header.userId = player->playerIndex;
        }
    }
}

/* Same as the original, except that racers on different courses pass through each other. */
RECOMP_PATCH void resolveRacePlayerBodyCollisions(void) {
    s32 i;
    s32 j;

    for (i = 0; i < RACE_PLAYER_COUNT - 1; i++) {
        for (j = i + 1; j < RACE_PLAYER_COUNT; j++) {
            RacePlayer* a = &gRacePlayers[i];
            RacePlayer* b = &gRacePlayers[j];
            s32 radius = a->collisionRadius + b->collisionRadius;
            s32 distance;
            s32 x;
            s32 y;
            s32 z;
            s16 angle;

            if (a->isActive == 0 || b->isActive == 0 || a->soundDisabled != 0 || b->soundDisabled != 0 ||
                ((a->stateFlags | b->stateFlags) & RACE_PLAYER_COLLISION_SQUASHED)) {
                continue;
            }
            if (courses_are_active() && player_course(i) != player_course(j)) {
                continue;
            }
            y = a->collisionBottomY - b->collisionBottomY;
            if (y < 0 ? -y > a->collisionHeight : y > b->collisionHeight) {
                continue;
            }
            x = a->pos.x - b->pos.x;
            x = x < 0 ? -x : x;
            z = a->pos.z - b->pos.z;
            z = z < 0 ? -z : z;
            if (x >= radius || z >= radius) {
                continue;
            }
            distance = integerSquareRoot64((s64)x * x + (s64)z * z);
            if (distance >= radius) {
                continue;
            }
            distance = -(radius - distance) / 2;
            angle = calculateFixedAngleBetweenXZPoints(a->pos.x, a->pos.z, b->pos.x, b->pos.z);
            x = (s64)-fixedSine(angle) * distance / 0x1000;
            z = (s64)fixedCosine(angle) * distance / 0x1000;

            /* An intangible racer does not move, so the other one moves twice as far. */
            if (a->stateFlags & PLAYER_FLAG_INTANGIBLE) {
                if (!(b->stateFlags & PLAYER_FLAG_INTANGIBLE)) {
                    b->pos.x -= x * 2;
                    b->pos.z += z * 2;
                }
            } else if (b->stateFlags & PLAYER_FLAG_INTANGIBLE) {
                a->pos.x += x * 2;
                a->pos.z -= z * 2;
            } else {
                a->pos.x += x;
                a->pos.z -= z;
                b->pos.x -= x;
                b->pos.z += z;
            }
        }
    }
}

/* Race positions and the progress meter. */

RECOMP_HOOK("updateRacePlayerRankings") void before_rankings(void) {
    updating_rankings = TRUE;
}

RECOMP_HOOK_RETURN("updateRacePlayerRankings") void after_rankings(void) {
    updating_rankings = FALSE;
}

RECOMP_HOOK("getRacePlayerRankingProgress") void before_progress(s32 player_index, s32* progress, s32* path_offset) {
    if (courses_are_active()) {
        progress_player = player_index;
        progress_result = progress;
        enter_course(player_course(player_index));
    }
}

/*
 * The meter at the side of the screen shows one course from top to bottom. With one player it shows
 * their course: racers on later courses wait at the bottom, and racers on earlier ones at the top. In
 * split screen the players share one meter, so each racer is shown on their own course.
 */
static s32 get_meter_progress(s32 player_index, s32 progress, s32 length) {
    const RacePlayer* player = &gRacePlayers[player_index];

    if (gPlayerCount == 1) {
        s32 lead = (player->lapDigit - gRacePlayers[0].lapDigit) * LEVEL_LENGTH + player_stage[player_index] -
                   player_stage[0];

        if (lead != 0) {
            return lead > 0 ? length : 0;
        }
    }
    /* The game counts the area around the lift as the top of the course. */
    if (player->mode == PLAYER_MODE_LIFT && player->updateState != LIFT_STATE_EXIT_AT_TOP) {
        return length;
    }
    return progress < 0 ? 0 : progress;
}

RECOMP_HOOK_RETURN("getRacePlayerRankingProgress") void after_progress(void) {
    s32 first_length;
    s32 length;

    if (!courses_are_active()) {
        return;
    }
    if (updating_rankings) {
        *progress_result += player_stage[progress_player] * STAGE_PROGRESS;
    } else {
        /* The game divides this by the length of the first course, so scale it to match. */
        first_length = gRaceCourseStartEntries[first_course].pathIndex * 8;
        length = gRaceCourseStartEntries[player_course(progress_player)].pathIndex * 8;
        *progress_result = get_meter_progress(progress_player, *progress_result, length) * first_length / length;
    }
    leave_course();
}

/* Music, view distance and cameras. */

/* Follows player 1. Moves on early, during the climb, so the old music is gone by the top of the lift. */
static void update_music(void) {
    const RacePlayer* player = &gRacePlayers[0];
    s32 stage = player_stage[0];

    if (player->mode == PLAYER_MODE_LIFT && player->updateState == LIFT_STATE_CLIMB) {
        stage++;
    }
    course_music_update(course_at_stage(stage));
}

/* Sets a view up again when its course needs a different view distance, using the game's own functions. */
static void update_view_distance(s32 view, s32 course) {
    ViewportState* state = &gViewportStates[view];
    s32 is_short = state->perspectiveNorm > SHORT_VIEW_PERSPECTIVE_NORM;
    s32 scale_x = state->viewport.vp.vscale[0] / 2;
    s32 scale_y = state->viewport.vp.vscale[1] / 2;

    if (state->screenBoundsValid == 0 || scale_y == 0 || is_short == (course == RACE_COURSE_SILVER_MOUNTAIN)) {
        return;
    }
    (is_short ? configureViewport : configureRaceViewport)(
        view, state->viewport.vp.vtrans[0] / 4, state->viewport.vp.vtrans[1] / 4, state->right - state->left,
        state->bottom - state->top, scale_x, scale_y, (f32)scale_x / scale_y);
}

RECOMP_PATCH void updateRaceCameras(void) {
    s32 i;

    for (i = 0; i < gRacePlayerCount; i++) {
        D_801124A0 = &gRaceCameras[i];
        if (courses_are_active()) {
            courses_set_current(player_course(i));
            update_view_distance(i, player_course(i));
        }
        D_801124A0->update();
    }
    if (courses_are_active()) {
        update_music();
        courses_set_current(first_course);
    }
}

/* Objects. Each one remembers the course it was created on. */

static s32 find_task_index(void* address) {
    u32 offset = (u32)address - (u32)D_80112898;

    return offset < TASK_COUNT * sizeof(CallbackTask) ? (s32)(offset / sizeof(CallbackTask)) : -1;
}

/*
 * The game allows 100 objects and 76 particles. Several courses can need more objects than that, so
 * each kind may borrow unused slots from the other. The total stays the same.
 */
static void share_task_slots(s32 type) {
    if (type == TASK_TYPE_OBJECT && gFreeCallbackTaskType0Count == 0 && gFreeCallbackTaskType5Count > 0) {
        gFreeCallbackTaskType5Count--;
        gFreeCallbackTaskType0Count++;
    } else if (type == TASK_TYPE_PARTICLE && gFreeCallbackTaskType5Count == 0 &&
               gFreeCallbackTaskType0Count > RESERVED_OBJECT_SLOTS) {
        gFreeCallbackTaskType0Count--;
        gFreeCallbackTaskType5Count++;
    }
}

/* Both creation functions take the last free task, so it is known before they run. */
static void prepare_new_task(s32 type) {
    s32 index;

    if (!courses_are_active() || gFreeCallbackTaskCount == 0) {
        return;
    }
    share_task_slots(type & 0xFF);
    index = find_task_index(gFreeCallbackTaskPool[gFreeCallbackTaskCount - 1]);
    if (index >= 0) {
        task_course[index] = (context_depth > 0 && (type & 0xFF) != TASK_TYPE_PROMPT)
                                 ? context_courses[context_depth - 1]
                                 : NO_COURSE;
        /* Includes things made by scenery, such as thrown pickups. */
        task_is_scenery[index] = creating_scenery && task_course[index] != NO_COURSE;
    }
}

RECOMP_HOOK("createCallbackTask") void before_create_task(CallbackTaskCallback callback, s32 type, s32 priority) {
    prepare_new_task(type);
}

RECOMP_HOOK("createCallbackTaskPreservingArgs")
void before_create_task_preserving_args(CallbackTaskCallback callback, s32 type, s32 priority) {
    prepare_new_task(type);
}

/* Scenery: signs, item boxes, coins, hazards and lift gates. */

static Fog get_fog(void) {
    Fog fog = { gFadeColorRed, gFadeColorGreen, gFadeColorBlue, gFadeTimer };

    return fog;
}

static void begin_scenery(s32 course) {
    enter_course(course);
    creating_scenery = TRUE;
}

static void end_scenery(void) {
    s32 course = context_courses[context_depth - 1];
    s32 i;

    creating_scenery = FALSE;
    course_has_scenery[course] = TRUE;
    course_fog[course] = get_fog();
    gate_requested[course] = FALSE;

    /* Two of the tasks, which draw the track and the items, serve every course. Keep only one of each. */
    for (i = 0; i < TASK_COUNT; i++) {
        CallbackTask* task = &D_80112898[i];

        if (!task->header.isActive || !task_is_scenery[i] ||
            (task->header.callback != (CallbackTaskCallback)initRaceCourseModelRenderTask &&
             task->header.callback != (CallbackTaskCallback)initRaceItemTextureEffects)) {
            continue;
        }
        task_is_scenery[i] = FALSE;
        task_course[i] = NO_COURSE;
        if (adding_scenery_mid_race) {
            removeCallbackTask(task);
        }
    }
    leave_course();
}

/* The game sets up the first course itself. */
RECOMP_HOOK("initRaceCourseSceneTasks") void before_create_scene(void) {
    if (courses_are_active() && !adding_scenery_mid_race) {
        begin_scenery(first_course);
    }
}

RECOMP_HOOK_RETURN("initRaceCourseSceneTasks") void after_create_scene(void) {
    if (courses_are_active() && !adding_scenery_mid_race) {
        end_scenery();
    }
}

static void add_scenery(s32 course) {
    Fog fog = get_fog();

    adding_scenery_mid_race = TRUE;
    begin_scenery(course);
    initRaceCourseSceneTasks();
    end_scenery();
    adding_scenery_mid_race = FALSE;

    /* Put back the first course's fog. Each view sets its own when it is drawn. */
    gFadeColorRed = fog.red;
    gFadeColorGreen = fog.green;
    gFadeColorBlue = fog.blue;
    gFadeTimer = fog.start;
}

static void remove_scenery(s32 course) {
    s32 i;

    for (i = 0; i < TASK_COUNT; i++) {
        if (D_80112898[i].header.isActive && task_is_scenery[i] && task_course[i] == course) {
            removeCallbackTask(&D_80112898[i]);
        }
    }
    scenery_memory_release(course);
    course_has_scenery[course] = FALSE;
}

static s32 is_anyone_on_course(s32 course) {
    s32 i;

    for (i = 0; i < RACE_PLAYER_COUNT; i++) {
        if (gRacePlayers[i].isActive != 0 && player_course(i) == course) {
            return TRUE;
        }
    }
    return FALSE;
}

static void update_scenery(void) {
    s32 i;

    /* Remove first, to make room. */
    for (i = 0; i < RACE_COURSE_COUNT; i++) {
        if (course_has_scenery[i] && !is_anyone_on_course(i)) {
            remove_scenery(i);
        }
    }
    for (i = 0; i < RACE_COURSE_COUNT; i++) {
        if (!course_has_scenery[i] && is_anyone_on_course(i)) {
            add_scenery(i);
        }
    }
}

static void run_scenery_task(CallbackTask* task, s32 course) {
    if (gate_requested[course]) {
        gMenuFlowState |= FLOW_OPEN_GATE;
    }
    creating_scenery = TRUE;
    scenery_memory_begin(course);
    task->header.callback(task);
    scenery_memory_end();
    creating_scenery = FALSE;

    /* The gate clears the signal when it opens. */
    gate_requested[course] = (gMenuFlowState & FLOW_OPEN_GATE) != 0;
    gMenuFlowState &= ~FLOW_OPEN_GATE;
}

static void run_task(CallbackTask* task) {
    s32 index = courses_are_active() ? find_task_index(task) : -1;
    s32 course = index >= 0 ? task_course[index] : NO_COURSE;

    if (course == NO_COURSE) {
        task->header.callback(task);
        return;
    }
    enter_course(course);
    if (task_is_scenery[index]) {
        run_scenery_task(task, course);
    } else {
        task->header.callback(task);
    }
    leave_course();
}

/* Runs every task. Used by menus and the results screen. */
RECOMP_PATCH void updateCallbackTasks(void) {
    gCurrentCallbackTask = gCallbackTaskActiveListHead;
    updateRemainingCallbackTasks();
}

RECOMP_PATCH void updateCallbackTasksWithMinPriority(s32 min_priority) {
    if (courses_are_active()) {
        update_scenery();
    }
    gCurrentCallbackTask = gCallbackTaskActiveListHead;
    while (gCurrentCallbackTask != NULL) {
        gCurrentCallbackTask->header.callbackTimer = 0;
        if (gCurrentCallbackTask->header.priority < min_priority) {
            break;
        }
        run_task(gCurrentCallbackTask);
        gCurrentCallbackTask = gCurrentCallbackTask->header.next;
    }
}

RECOMP_PATCH void updateRemainingCallbackTasks(void) {
    while (gCurrentCallbackTask != NULL) {
        gCurrentCallbackTask->header.callbackTimer = 0;
        run_task(gCurrentCallbackTask);
        gCurrentCallbackTask = gCurrentCallbackTask->header.next;
    }
}

/* Drawing. */

/* Finds which course something is on, from the argument its drawing function is given. */
static s32 find_drawing_course(const RenderCallbackNode* node) {
    u32 player_offset = (u32)node->arg - (u32)gRacePlayers;
    s32 index;

    /* The track and sky are drawn in every view, using that view's course. */
    if (node->callback == (RenderCallback)renderRaceCourseModel ||
        node->callback == (RenderCallback)renderRaceCourseBackdrop) {
        return NO_COURSE;
    }
    if (player_offset < sizeof(gRacePlayers)) {
        return player_course(player_offset / sizeof(RacePlayer));
    }
    index = find_task_index(node->arg);
    return index >= 0 ? task_course[index] : NO_COURSE;
}

static s32 is_first_view_of_course(s32 view, s32 course) {
    s32 i;

    for (i = 0; i < view; i++) {
        if (gViewportStates[i].screenBoundsValid != 0 && player_course(i) == course) {
            return FALSE;
        }
    }
    return TRUE;
}

static s32 has_display_list_space(void) {
    return (u32)gRegionAllocPtr - (u32)gCurrentFrameRenderData - sizeof(FrameRenderData) < DISPLAY_LIST_LIMIT;
}

static void draw_fog(s32 course) {
    const Fog* fog = &course_fog[course];

    if (course_has_scenery[course]) {
        gDPPipeSync(gRegionAllocPtr++);
        gSPFogPosition(gRegionAllocPtr++, fog->start, FOG_END);
        gDPSetFogColor(gRegionAllocPtr++, fog->red, fog->green, fog->blue, 255);
    }
}

/* Draws a list of things in the current view. Things on other courses are skipped. */
RECOMP_PATCH void runRenderCallbacks(RenderCallbackNode** queue) {
    RenderCallbackNode* node = *queue;
    s32 view = gCurrentViewportIndex;
    s32 is_race_view = courses_are_active() && view < RACE_PLAYER_COUNT;
    s32 view_course;
    u8 matrices_dirty;
    s16 lap_count;

    if (!is_race_view) {
        for (; node != NULL && has_display_list_space(); node = node->next) {
            node->callback(node->arg);
        }
        return;
    }

    view_course = player_course(view);
    courses_set_current(view_course);
    if (node != NULL && has_display_list_space()) {
        draw_fog(view_course);
    }
    for (; node != NULL && has_display_list_space(); node = node->next) {
        s32 course = find_drawing_course(node);

        if (course == NO_COURSE) {
            node->callback(node->arg);
        } else if (course == view_course) {
            /* Objects work out their position in the first view that draws them and reuse it after. */
            matrices_dirty = gRenderMatricesDirty;
            gRenderMatricesDirty = is_first_view_of_course(view, course);
            lap_count = gRaceLapCount;
            if (player_stage[view] != LAST_STAGE) {
                /* Otherwise the sign at the end of every course would say it is the finish. */
                gRaceLapCount++;
            }
            node->callback(node->arg);
            gRaceLapCount = lap_count;
            gRenderMatricesDirty = matrices_dirty;
        }
    }
    courses_set_current(first_course);
}
