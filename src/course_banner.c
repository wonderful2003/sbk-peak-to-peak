/*
 * Shows the name of each course as a player arrives on it.
 *
 * Uses the banner the game shows at the start of a race. Its drawing function takes the name from the
 * current course, which is set to the right one while each player's view is drawn.
 */
#include "course_banner.h"

#include "game/engine/callback_task_scheduler.h"
#include "game/engine/render_callback.h"
#include "game/engine/system_render.h"
#include "game/menu/renderer/menu_screen_effects.h"
#include "game/race/player/race_player_input.h"

#define TASK_TYPE_PROMPT 6
#define PRIORITY 0x64

/* The same length and fade as at the start of a race. */
#define HOLD_FRAMES 62
#define FADE_STEP 0x20
#define FULLY_VISIBLE 0xFF

extern RenderCallbackNode* gRaceOverlayRenderCallbackList;
extern u8 gCurrentViewportIndex;
void drawCourseRecordBanner(MenuScreenEffectActor* banner);

/*
 * How far above the middle of the view to draw it. The game uses the middle, where the racer is. Any
 * higher than this would cover the item boxes, which are in a different place for each number of players.
 */
static s32 get_height(void) {
    return gPlayerCount == 1 ? 40 : gPlayerCount == 2 ? 0 : 15;
}

static void draw_banner(MenuScreenEffectActor* banner) {
    s16 center_y = gMenuViewportCenterY;

    if (banner->index != gCurrentViewportIndex) {
        return;
    }
    gMenuViewportCenterY -= get_height();
    drawCourseRecordBanner(banner);
    gMenuViewportCenterY = center_y;
}

/* The drawing function reads how visible the banner is from unk18.half.lo. */
static void update_banner(MenuScreenEffectActor* banner) {
    s16* alpha = &banner->unk18.half.lo;

    if (banner->timer < HOLD_FRAMES) {
        *alpha += FADE_STEP;
        if (*alpha >= FULLY_VISIBLE) {
            *alpha = FULLY_VISIBLE;
            banner->timer++;
        }
    } else {
        *alpha -= FADE_STEP;
        if (*alpha <= 0) {
            removeCallbackTask(banner);
            return;
        }
    }
    addRenderCallback(&gRaceOverlayRenderCallbackList, (RenderCallback)draw_banner, banner);
}

void course_banner_show(s32 player_index) {
    MenuScreenEffectActor* banner;

    if (player_index >= gPlayerCount) {
        return;
    }
    banner = createCallbackTask((CallbackTaskCallback)update_banner, TASK_TYPE_PROMPT, PRIORITY);
    if (banner != NULL) {
        /* Everything else in a new task is already zero. */
        banner->index = player_index;
    }
}
