/*
 * The courses in Peak to Peak, and the picture on the course select screen where they are chosen.
 *
 * The picture is a grid of all nine courses. They are raced in reading order, skipping any that are off.
 */
#include "course_setup.h"

#include "modding.h"

#include "game/audio/sound_manager.h"
#include "game/engine/asset_manager.h"
#include "game/engine/callback_task_scheduler.h"
#include "game/engine/controller_input.h"
#include "game/engine/relocatable_heap.h"
#include "game/engine/render_callback.h"
#include "game/engine/system_render.h"
#include "game/engine/system_runtime.h"
#include "game/menu/character_select/character_select_course_menu.h"
#include "game/menu/character_select/character_select_course_ui.h"
#include "game/menu/renderer/menu_render_utils.h"
#include "game/menu/renderer/menu_renderer.h"
#include "game/race/player/race_player_input.h"
#include "game/race/race_state.h"

#define SLOT_COUNT 9
#define SLOTS_PER_ROW 3

#define HANDLE_FRAMES 0x21
#define SPRITE_FIRST_NUMBER 0x29
#define FULL_SIZE 0x20

/* The screen's steps, in gRacePlayers[0].menuState. */
#define MENU_LEAVING 7

/* Pictures slide down from above the screen, and leave to the right. */
#define PICTURE_X -0x8
#define PICTURE_Y -0x48
#define PICTURE_HIDDEN_Y -0x140
#define PICTURE_GONE_X 0x94
#define PICTURE_SPEED_Y 0x24
#define PICTURE_SPEED_X 0x20
#define PICTURE_TILE_COUNT 21
/* Same as the picture for the way out, so it is drawn just below that one. */
#define PICTURE_PRIORITY 0x61

#define SLOT_SIZE 48
#define CURSOR_THICKNESS 2

#define SCREEN_RIGHT (320 << 2)
#define SCREEN_BOTTOM (240 << 2)

#define BRIGHTNESS_OFF 70

#define SOUND_MOVE 0x19
#define SOUND_CHANGE 0x18
#define SOUND_NOT_ALLOWED 0x46
#define SOUND_VOLUME 0x32

#define BUTTON_SWITCH Z_TRIG
#define BUTTON_GRAB R_TRIG

extern Gfx* gRegionAllocPtr;
extern s32 gMenuFlowState;
/* Each picture is 21 tiles. The game splits this table over two names, but it is stored as one. */
extern u16 gCharacterSelectCoursePreviewFrameTileMaps[];

/* Rows of the course select list, in the order the game shows them. */
static const u8 row_courses[SLOT_COUNT] = {
    RACE_COURSE_ROOKIE_MOUNTAIN,  RACE_COURSE_BIG_SNOWMAN,     RACE_COURSE_SUNSET_ROCK,
    RACE_COURSE_NIGHT_HIGHWAY,    RACE_COURSE_GRASS_VALLEY,    RACE_COURSE_DIZZY_LAND,
    RACE_COURSE_QUICKSAND_VALLEY, RACE_COURSE_SILVER_MOUNTAIN, RACE_COURSE_NINJA_LAND,
};

/* Which course, as a row, is in each slot of the grid. */
static u8 slot_rows[SLOT_COUNT] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
static u8 row_is_off[SLOT_COUNT];

static s32 cursor;
static s32 is_editing;
/* True while moving the cursor also moves the course under it. */
static s32 is_holding;
static s32 blink_timer;

s32 course_setup_length(void) {
    s32 length = 0;
    s32 i;

    for (i = 0; i < SLOT_COUNT; i++) {
        length += !row_is_off[i];
    }
    return length;
}

s32 course_setup_row(s32 position) {
    s32 i;

    for (i = 0; i < SLOT_COUNT; i++) {
        if (!row_is_off[slot_rows[i]] && position-- == 0) {
            return slot_rows[i];
        }
    }
    return 0;
}

s32 course_setup_course(s32 position) {
    return row_courses[course_setup_row(position)];
}

/* Choosing the courses. */

static void move_cursor(s32 pressed) {
    s32 x = cursor % SLOTS_PER_ROW;
    s32 y = cursor / SLOTS_PER_ROW;
    s32 target;

    if ((pressed & (STICK_LEFT | L_JPAD)) && x > 0) {
        x--;
    } else if ((pressed & (STICK_RIGHT | R_JPAD)) && x < SLOTS_PER_ROW - 1) {
        x++;
    } else if ((pressed & (STICK_UP | U_JPAD)) && y > 0) {
        y--;
    } else if ((pressed & (STICK_DOWN | D_JPAD)) && y < SLOTS_PER_ROW - 1) {
        y++;
    }

    target = y * SLOTS_PER_ROW + x;
    if (target == cursor) {
        return;
    }
    if (is_holding) {
        u8 row = slot_rows[cursor];

        slot_rows[cursor] = slot_rows[target];
        slot_rows[target] = row;
    }
    cursor = target;
    enqueueSoundEffect(SOUND_MOVE, SOUND_VOLUME);
}

void course_setup_edit(void) {
    s32 pressed = gPlayerInputPressed[0];

    is_editing = TRUE;
    blink_timer++;
    move_cursor(pressed);

    if (pressed & BUTTON_GRAB) {
        is_holding = !is_holding;
        enqueueSoundEffect(SOUND_CHANGE, SOUND_VOLUME);
    }
    if (pressed & BUTTON_SWITCH) {
        u8* is_off = &row_is_off[slot_rows[cursor]];

        if (!*is_off && course_setup_length() == 1) {
            enqueueSoundEffect(SOUND_NOT_ALLOWED, SOUND_VOLUME);
        } else {
            *is_off = !*is_off;
            enqueueSoundEffect(SOUND_CHANGE, SOUND_VOLUME);
        }
    }
}

void course_setup_stop_editing(void) {
    is_editing = FALSE;
    is_holding = FALSE;
}

/* The picture. Each course's own picture is drawn at a third of its normal size. */

/* Where tile `index` of a picture goes. Sixteen small tiles, then two on each edge, then the corner. */
static void get_tile_position(s32 index, s32* x, s32* y) {
    if (index < 16) {
        *x = (index & 3) * 32;
        *y = (index >> 2) * 32;
    } else {
        *x = index == 18 ? 0 : index == 19 ? 64 : 128;
        *y = index == 16 ? 0 : index == 17 ? 64 : 128;
    }
}

/* From pixels in a full-size picture to quarters of a pixel in a small one, rounding up. */
static s32 shrink(s32 pixels) {
    return (pixels * 4 + SLOTS_PER_ROW - 1) / SLOTS_PER_ROW;
}

/* Positions here are in quarters of a pixel, which is what the renderer uses. */
static void draw_small_tile(s32 left, s32 top, s32 tile_x, s32 tile_y, u16 tile) {
    AssetTable* table = getRelocatableHeapBlockBase(gAssetHandles[HANDLE_FRAMES]);
    AssetTableEntry* entry = &table->entries[tile];
    u8* palettes = (u8*)&table->entries[table->entryCount];
    /* These do not divide evenly. Rounding every edge the same way leaves no gaps between tiles. */
    s32 x0 = left + shrink(tile_x);
    s32 y0 = top + shrink(tile_y);
    s32 x1 = left + shrink(tile_x + entry->width);
    s32 y1 = top + shrink(tile_y + entry->height);
    /* Where to start in the tile, in 1/32 of a pixel, to make up for the rounding. */
    s32 s = (shrink(tile_x) * SLOTS_PER_ROW - tile_x * 4) * 8;
    s32 t = (shrink(tile_y) * SLOTS_PER_ROW - tile_y * 4) * 8;

    if (x0 >= SCREEN_RIGHT || y0 >= SCREEN_BOTTOM || x1 <= 0 || y1 <= 0) {
        return;
    }
    if (x0 < 0) {
        s -= x0 * SLOTS_PER_ROW * 8;
        x0 = 0;
    }
    if (y0 < 0) {
        t -= y0 * SLOTS_PER_ROW * 8;
        y0 = 0;
    }
    if (x1 > SCREEN_RIGHT) {
        x1 = SCREEN_RIGHT;
    }
    if (y1 > SCREEN_BOTTOM) {
        y1 = SCREEN_BOTTOM;
    }
    /* Ends on the last pixel of the tile, so the edge can never show what is stored after it. */
    gDPLoadTextureTile(gRegionAllocPtr++, (u8*)table + entry->imageOffset, G_IM_FMT_CI, G_IM_SIZ_8b, entry->width,
                       entry->height, 0, 0, entry->width - 1, entry->height - 1, 0, G_TX_CLAMP, G_TX_CLAMP,
                       G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gDPLoadTLUT_pal256(gRegionAllocPtr++, palettes + (entry->paletteIndex << 5));
    gSPTextureRectangle(gRegionAllocPtr++, x0, y0, x1, y1, G_TX_RENDERTILE, s, t, SLOTS_PER_ROW << 10,
                        SLOTS_PER_ROW << 10);
}

static void draw_course(s32 left, s32 top, s32 row, s32 is_off) {
    s32 i;

    if (is_off) {
        gDPPipeSync(gRegionAllocPtr++);
        gDPSetCombineMode(gRegionAllocPtr++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
        gDPSetPrimColor(gRegionAllocPtr++, 0, 0, BRIGHTNESS_OFF, BRIGHTNESS_OFF, BRIGHTNESS_OFF, 0xFF);
    }
    for (i = 0; i < PICTURE_TILE_COUNT; i++) {
        s32 x;
        s32 y;

        get_tile_position(i, &x, &y);
        draw_small_tile(left * 4, top * 4, x, y,
                        gCharacterSelectCoursePreviewFrameTileMaps[row * PICTURE_TILE_COUNT + i]);
    }
    if (is_off) {
        gSPDisplayList(gRegionAllocPtr++, gMenuRenderModeResetDl);
    }
}

/* Yellow, or flashing white while holding a course. */
static void draw_cursor(s32 left, s32 top) {
    s32 right = left + SLOT_SIZE - 1;
    s32 bottom = top + SLOT_SIZE - 1;
    s32 inner = CURSOR_THICKNESS - 1;
    s32 blue = is_holding && (blink_timer & 8) ? 255 : 0;

    drawMenuSolidRect(left, top, right, top + inner, 255, 255, blue);
    drawMenuSolidRect(left, bottom - inner, right, bottom, 255, 255, blue);
    drawMenuSolidRect(left, top, left + inner, bottom, 255, 255, blue);
    drawMenuSolidRect(right - inner, top, right, bottom, 255, 255, blue);
}

static void draw_picture(CharacterSelectCourseWidgetActor* picture) {
    s32 position = 0;
    s32 i;

    for (i = 0; i < SLOT_COUNT; i++) {
        s32 x = picture->x + i % SLOTS_PER_ROW * SLOT_SIZE;
        s32 y = picture->y + i / SLOTS_PER_ROW * SLOT_SIZE;
        s32 row = slot_rows[i];

        draw_course(x + gMenuViewportCenterX, y + gMenuViewportCenterY, row, row_is_off[row]);
        if (!row_is_off[row]) {
            drawMenuSprite(x, y + 2, getRelocatableHeapBlockBase(gAssetHandles[HANDLE_FRAMES]),
                           SPRITE_FIRST_NUMBER + position, FULL_SIZE, FULL_SIZE, 0, 0);
            position++;
        }
    }
    if (is_editing) {
        draw_cursor(picture->x + cursor % SLOTS_PER_ROW * SLOT_SIZE + gMenuViewportCenterX,
                    picture->y + cursor / SLOTS_PER_ROW * SLOT_SIZE + gMenuViewportCenterY);
    }
}

/* Moves like the game's own pictures, which each have a copy of this code. */
static void update_picture(CharacterSelectCourseWidgetActor* picture) {
    s32 target = gRaceCourseIndex.signedValue >= gCharacterSelectCourseExitOptionIndex - 1 ? PICTURE_Y
                                                                                        : PICTURE_HIDDEN_Y;

    if (gRacePlayers[0].menuState >= MENU_LEAVING) {
        picture->x += PICTURE_SPEED_X;
        if (picture->x >= PICTURE_GONE_X) {
            removeCallbackTask(picture);
            return;
        }
    } else if (picture->y < target) {
        picture->y = picture->y + PICTURE_SPEED_Y < target ? picture->y + PICTURE_SPEED_Y : target;
    } else if (picture->y > target) {
        picture->y = picture->y - PICTURE_SPEED_Y > target ? picture->y - PICTURE_SPEED_Y : target;
    } else {
        /* The screen counts the pictures that have stopped, and ignores the A button until all have. */
        gMenuFlowState++;
    }
    if (picture->y != PICTURE_HIDDEN_Y) {
        addRenderCallback(&gMenuRenderCallbackList, (RenderCallback)draw_picture, picture);
    }
}

void course_setup_create_picture(void) {
    CharacterSelectCourseWidgetActor* picture =
        createCallbackTask((CallbackTaskCallback)update_picture, 0, PICTURE_PRIORITY);

    if (picture != NULL) {
        picture->x = PICTURE_X;
        picture->y = PICTURE_HIDDEN_Y;
    }
}
