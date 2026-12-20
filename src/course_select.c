/*
 * Adds "Peak to Peak" to the course select screen, between the last course and the way out.
 *
 * The game keeps a list of course ids for the screen. While the screen is open, gRaceCourseIndex is the
 * selected row of that list. When it closes, the game swaps the row for the course id in it.
 */
#include "course_select.h"

#include "course_setup.h"
#include "modding.h"
#include "race_results.h"

#include "game/engine/asset_manager.h"
#include "game/engine/callback_task_scheduler.h"
#include "game/engine/relocatable_heap.h"
#include "game/engine/render_callback.h"
#include "game/engine/system_render.h"
#include "game/menu/character_select/character_select_course_menu.h"
#include "game/menu/character_select/character_select_course_ui.h"
#include "game/menu/main_menu/controller_main_menu_flow.h"
#include "game/menu/renderer/menu_render_utils.h"
#include "game/menu/renderer/menu_renderer.h"
#include "game/menu/splitscreen_select/race_splitscreen_select_ui.h"
#include "game/race/player/race_player_input.h"
#include "game/race/race_state.h"
#include "game/save_data.h"

/* Stands for Peak to Peak in the list. Not a real course, so it must never reach a race. */
#define PEAK_TO_PEAK_ID 20

/* The game has one list for each amount of unlocked courses. The first has six, the last all nine. */
#define UNLOCK_LEVEL_COUNT 4
#define FEWEST_COURSES 6
#define COURSE_COUNT 9
#define LIST_END -1

#define RACE_MODE 0

#define HANDLE_FRAMES 0x21
#define HANDLE_ICONS 0x24

/* Sprites in the frames asset. */
#define SPRITE_LABEL_TIME_ATTACK 0xA
#define SPRITE_LABEL_BOARD_SHOP 0xB
#define SPRITE_LABEL_BEFORE_BIG_SNOWMAN 0x12
#define SPRITE_LABEL_ROOKIE 0x1C
#define SPRITE_LABEL_EXIT_ONE_PLAYER 0x1B
#define SPRITE_LABEL_EXIT_MULTIPLAYER 0x1E
#define SPRITE_PRIZES_LEFT 0x21
#define SPRITE_PRIZES_RIGHT 0x22
#define SPRITE_LENGTH 0x23
#define SPRITE_METRES 0x24
#define SPRITE_DIFFICULTY 0x25
#define SPRITE_RESULTS_TITLE 0x26
#define SPRITE_RESULTS 0x27
#define SPRITE_FIRST_NUMBER 0x29

/* Sprites in the icons asset. */
#define SPRITE_BUTTON 0x5
#define SPRITE_FIRST_CUP 0x1A
#define SPRITE_STAR 0x25
#define SPRITE_HALF_STAR 0x26

#define FULL_SIZE 0x20
#define FULL_ALPHA 0x100
#define PALETTE_FLASH 0xFF
#define PALETTE_FIRST_CUP 6

#define LABEL_WIDTH 104
#define LABEL_EDGE 8
#define LABEL_HEIGHT 16

#define LETTER_TOP 2
#define LETTER_WIDTH 7
#define LETTER_HEIGHT 12
#define LETTER_GAP 2
#define LETTER_SPACE 6

/* An open course: waiting for A or B, then asking YES or NO. */
#define SUBMENU_WAITING 2
#define SUBMENU_ASKING 3
/* Values of gRacePlayers[0].menuState from here up mean the course is being closed. */
#define MENU_CLOSING 3

#define GLYPH_A 0xA
#define GLYPH_DASH 0x2B
#define GLYPH_PERIOD 0x2C
#define GLYPH_QUESTION 0x30
#define GLYPH_COLOR 0xFFFC
#define GLYPH_NEWLINE 0xFFFD
#define GLYPH_SPACE 0xFFFE
#define GLYPH_END 0xFFFF
#define MAX_GLYPHS 80

#define COLOR_WHITE 0
#define COLOR_LIGHT_BLUE 7
#define COLOR_YELLOW 6

typedef struct {
    u8 sprite;
    u8 x;
} Letter;

extern u8 gHighestUnlockedCourse;
extern u8 gCourseSelectFromRaceTypeMenu;
extern u16 gCharacterSelectCourseStatsScoreValues[COURSE_COUNT + 1];
extern u8 gCharacterSelectCourseDifficultyRatings[];
extern u8 gCharacterSelectCourseMedalScoreThresholds[];
extern MenuGlyphScript gCharacterSelectCourseNameText[][0x4A];

static s32 selected;
/* True while the screen is showing Peak to Peak in its list. */
static s32 offered;
static CharacterSelectCourseMenuFrameActor* starting_list;
static CharacterSelectCourseWidgetActor* starting_cursor;

s32 peak_to_peak_is_selected(void) {
    return selected;
}

static s16* course_list(s32 unlock_level) {
    return (s16*)gCharacterSelectCourseMenuData.courseOptionsByUnlock + unlock_level * 11;
}

static void set_offered(s32 is_offered) {
    s32 i;

    offered = is_offered;
    for (i = 0; i < UNLOCK_LEVEL_COUNT; i++) {
        s16* end = course_list(i) + FEWEST_COURSES + i;

        end[0] = is_offered ? PEAK_TO_PEAK_ID : LIST_END;
        /* The original has a zero after the end of each list. */
        end[1] = is_offered ? LIST_END : 0;
    }
}

static s32 is_peak_to_peak_row(s32 row) {
    return offered && row == gCharacterSelectCourseExitOptionIndex - 1;
}

/* Opening and closing the screen. */

static void before_open(void) {
    set_offered(gRaceSplitscreenMode == RACE_MODE && gCourseSelectFromRaceTypeMenu == 0);
    if (offered && selected) {
        /* Start on Peak to Peak again after a race. */
        gRaceCourseIndex.signedValue = PEAK_TO_PEAK_ID;
    }
}

/* The game may just have swapped the selected row for a course id. No row number is this high. */
static void after_close(void) {
    if (gRaceCourseIndex.signedValue == PEAK_TO_PEAK_ID) {
        gRaceCourseIndex.signedValue = course_setup_course(0);
        selected = TRUE;
    }
}

RECOMP_HOOK("initCharacterSelectCourseMenuFromRaceTypeSelect") void before_open_from_race_type(void) {
    before_open();
}

RECOMP_HOOK("initCharacterSelectCourseMenuFromRace") void before_open_from_race(void) {
    before_open();
}

RECOMP_HOOK("initCharacterSelectCourseMenuFromPlayerSelect") void before_open_from_player_select(void) {
    before_open();
}

/* Forget the last choice once the screen has opened. */
RECOMP_HOOK("updateCharacterSelectCourseMenu") void before_update_screen(void) {
    selected = FALSE;
}

/* Backing out. */
RECOMP_HOOK_RETURN("handleCharacterSelectCourseSelection") void after_handle_selection(void) {
    after_close();
}

/* Going to the race. */
RECOMP_HOOK_RETURN("fadeOutCharacterSelectCourseMenu") void after_fade_out(void) {
    after_close();
}

/* With eight courses unlocked, an extra row would not fit. Use the spacing the game has for nine. */
#define TIGHT_UNLOCK_LEVEL 2
#define TIGHT_SPACING 0x13

RECOMP_HOOK("initCharacterSelectUnlockedCourseList")
void before_init_list(CharacterSelectCourseMenuFrameActor* list) {
    starting_list = list;
}

RECOMP_HOOK_RETURN("initCharacterSelectUnlockedCourseList") void after_init_list(void) {
    s32 i;

    if (offered && gHighestUnlockedCourse == TIGHT_UNLOCK_LEVEL) {
        starting_list->itemSpacing = TIGHT_SPACING;
        for (i = 0; i < 11; i++) {
            starting_list->y[i] = starting_list->baseY + i * TIGHT_SPACING;
        }
    }
}

RECOMP_HOOK("initCharacterSelectCourseListCursor")
void before_init_cursor(CharacterSelectCourseWidgetActor* cursor) {
    starting_cursor = cursor;
}

RECOMP_HOOK_RETURN("initCharacterSelectCourseListCursor") void after_init_cursor(void) {
    if (offered && gHighestUnlockedCourse == TIGHT_UNLOCK_LEVEL) {
        starting_cursor->selection.bytes.rowSpacing = TIGHT_SPACING;
    }
}

/* Choosing which courses Peak to Peak has. */

static s32 is_choosing_courses(void) {
    return is_peak_to_peak_row(gRaceCourseIndex.signedValue) &&
           gCharacterSelectCourseCursorState.submenuState == SUBMENU_WAITING && gRacePlayers[0].menuState < MENU_CLOSING;
}

/* Runs each frame while a course is open, before the game looks at the A and B buttons. */
RECOMP_HOOK("updateCharacterSelectCourseSubmenu") void before_update_submenu(void) {
    if (is_choosing_courses()) {
        course_setup_edit();
    } else {
        course_setup_stop_editing();
    }
}

/* Drawing. */

/* Draws text in the game's small menu font. '{' and '}' switch to light blue and yellow. */
static void draw_text(s16 x, s16 y, const char* text, u16 alpha) {
    static MenuGlyphScript script[MAX_GLYPHS];
    s32 length = 0;

    for (; *text != '\0' && length < MAX_GLYPHS - 2; text++) {
        char c = *text;

        if (c >= '0' && c <= '9') {
            script[length++] = c - '0';
        } else if (c >= 'A' && c <= 'Z') {
            script[length++] = c - 'A' + GLYPH_A;
        } else if (c == '{' || c == '}') {
            script[length++] = GLYPH_COLOR;
            script[length++] = c == '{' ? COLOR_LIGHT_BLUE : COLOR_YELLOW;
        } else if (c == '\n') {
            script[length++] = GLYPH_NEWLINE;
        } else if (c == '-') {
            script[length++] = GLYPH_DASH;
        } else if (c == '.') {
            script[length++] = GLYPH_PERIOD;
        } else if (c == '?') {
            script[length++] = GLYPH_QUESTION;
        } else {
            script[length++] = GLYPH_SPACE;
        }
    }
    script[length] = GLYPH_END;
    drawMenuGlyphScript(x, y, script, 1, alpha, COLOR_WHITE);
}

/* Draws a number that lines up on the right, `width` characters wide. */
static void draw_number(s16 x, s16 y, s32 value, s32 width, u16 alpha) {
    u8 text[12];
    s32 i;

    for (i = 0; i < width; i++) {
        text[i] = ' ';
    }
    text[width] = '\0';
    for (i = width - 1; i >= 0; i--) {
        text[i] = '0' + value % 10;
        value /= 10;
        if (value == 0) {
            break;
        }
    }
    drawMenuAsciiText(x, y, text, 0, alpha);
}

static void draw_frame_sprite(s16 x, s16 y, u16 sprite, u8 palette) {
    drawMenuSprite(x, y, getRelocatableHeapBlockBase(gAssetHandles[HANDLE_FRAMES]), sprite, FULL_SIZE, FULL_SIZE, 0,
                   palette);
}

static void draw_frame_part(s16 x, s16 y, u16 sprite, u8 source_x, u8 source_y, u8 width, u8 height, s32 stretch) {
    drawMenuSpriteSubrect(x, y, getRelocatableHeapBlockBase(gAssetHandles[HANDLE_FRAMES]), sprite, source_x, source_y,
                          width, height, FULL_SIZE * stretch, FULL_SIZE);
}

/* There is no empty label, so this makes one from the parts of Rookie Mt.'s that have no letters. */
static void draw_empty_label(s16 x, s16 y) {
    draw_frame_part(x, y, SPRITE_LABEL_ROOKIE, 0, 0, LABEL_EDGE, LABEL_HEIGHT, 1);
    draw_frame_part(x + LABEL_EDGE, y, SPRITE_LABEL_ROOKIE, 4, 0, LABEL_EDGE, LABEL_HEIGHT, LABEL_WIDTH / LABEL_EDGE - 2);
    draw_frame_part(x + LABEL_WIDTH - LABEL_EDGE, y, SPRITE_LABEL_ROOKIE, LABEL_WIDTH - LABEL_EDGE, 0, LABEL_EDGE,
                    LABEL_HEIGHT, 1);
}

/* Letters on this screen are part of each label's picture. These are where to find the ones we need. */
static void draw_label_name(s16 x, s16 y) {
    static const Letter letters[] = {
        ['P'] = { SPRITE_LABEL_BOARD_SHOP, 84 },  ['O'] = { SPRITE_LABEL_BOARD_SHOP, 14 },
        ['E'] = { SPRITE_LABEL_TIME_ATTACK, 27 }, ['A'] = { SPRITE_LABEL_TIME_ATTACK, 43 },
        ['T'] = { SPRITE_LABEL_TIME_ATTACK, 51 }, ['K'] = { SPRITE_LABEL_TIME_ATTACK, 85 },
    };
    const char* name;

    for (name = "PEAK TO PEAK"; *name != '\0'; name++) {
        if (*name == ' ') {
            x += LETTER_SPACE - LETTER_GAP;
            continue;
        }
        draw_frame_part(x, y, letters[(u8)*name].sprite, letters[(u8)*name].x, LETTER_TOP, LETTER_WIDTH, LETTER_HEIGHT, 1);
        x += LETTER_WIDTH + LETTER_GAP;
    }
}

static void draw_peak_to_peak_label(s16 x, s16 y, s32 is_flashing) {
    draw_empty_label(x, y);
    if (!is_flashing) {
        draw_label_name(x + 4, y + 1);
    }
}

/* Draws the list of courses. Same as the original, with an extra row. */
RECOMP_PATCH void drawCharacterSelectCourseListOptions(CharacterSelectCourseMenuFrameActor* list) {
    s16* courses;
    s32 row;

    if (gRaceSplitscreenMode == 0 || gRaceSplitscreenMode == 2) {
        courses = course_list(gHighestUnlockedCourse);
    } else if (gRaceTypeSelection >= 3) {
        courses = gCharacterSelectCourseMenuData.shortCourseOptions;
    } else {
        courses = gCharacterSelectCourseMenuData.singleCourseOption;
    }

    for (row = 0; row < list->itemCount; row++) {
        s16 x = list->x[row];
        s16 y = list->y[row];
        s32 is_flashing = row == gRaceCourseIndex.signedValue && gMenuSelectionConfirmTimer > 0 &&
                          gMenuSelectionConfirmTimer < 8 && (gMenuSelectionConfirmTimer & 1);
        u8 palette = is_flashing ? PALETTE_FLASH : 0;

        if (row == 0) {
            draw_frame_sprite(x, y, SPRITE_LABEL_ROOKIE, palette);
        } else if (row == gCharacterSelectCourseExitOptionIndex) {
            draw_frame_sprite(x, y, gPlayerCount == 1 ? SPRITE_LABEL_EXIT_ONE_PLAYER : SPRITE_LABEL_EXIT_MULTIPLAYER,
                              palette);
            continue;
        } else if (is_peak_to_peak_row(row)) {
            draw_peak_to_peak_label(x, y, is_flashing);
            draw_frame_sprite(x - 0x10, y, SPRITE_FIRST_NUMBER + row, 0);
            continue;
        } else {
            draw_frame_sprite(x, y, SPRITE_LABEL_BEFORE_BIG_SNOWMAN + row, palette);
        }

        if (gPlayerCount == 1 && gGameSaveDataBuffer[0].cupPlacements[courses[row]] != 0) {
            drawMenuSprite(x - 0x10, y, getRelocatableHeapBlockBase(gAssetHandles[HANDLE_ICONS]),
                           SPRITE_FIRST_CUP + row, FULL_SIZE, FULL_SIZE, 0,
                           gGameSaveDataBuffer[0].cupPlacements[courses[row]] + PALETTE_FIRST_CUP);
        } else {
            draw_frame_sprite(x - 0x10, y, SPRITE_FIRST_NUMBER + row, 0);
        }
    }
}

static void draw_fading_sprite(s16 x, s16 y, s32 asset, u16 sprite, u16 alpha) {
    drawMenuSpriteWithAlpha(x, y, getRelocatableHeapBlockBase(gAssetHandles[asset]), sprite, FULL_SIZE, FULL_SIZE, 0,
                            alpha, 0);
}

/* Draws a course's length and difficulty. Same as the original, except for Peak to Peak. */
RECOMP_PATCH void drawCharacterSelectCourseStatsBadge(CharacterSelectCourseWidgetActor* badge) {
    s32 row = gRaceCourseIndex.signedValue;
    u16 alpha = badge->sprite.index;
    s16 x = badge->x;
    s16 y = badge->y;
    s32 stars;
    s32 i;

    /* Hidden while choosing courses, because it would cover the last one. */
    if (row == gCharacterSelectCourseExitOptionIndex || is_choosing_courses()) {
        return;
    }
    drawMenuPanelBackdrop(x, y, 0x3800, 0x5800);
    draw_fading_sprite(x + 4, y + 4, HANDLE_FRAMES, SPRITE_LENGTH, alpha);
    if (is_peak_to_peak_row(row)) {
        s32 length = 0;

        stars = 0;
        for (i = 0; i < course_setup_length(); i++) {
            s32 course = course_setup_row(i);

            length += gCharacterSelectCourseStatsScoreValues[course];
            if (gCharacterSelectCourseDifficultyRatings[course] > stars) {
                stars = gCharacterSelectCourseDifficultyRatings[course];
            }
        }
        draw_number(x, y + 0xC, length, 5, alpha);
    } else {
        stars = gCharacterSelectCourseDifficultyRatings[row];
        draw_number(x + 8, y + 0xC, gCharacterSelectCourseStatsScoreValues[row], 4, alpha);
    }
    draw_fading_sprite(x + 0x28, y + 0xC, HANDLE_FRAMES, SPRITE_METRES, alpha);
    draw_fading_sprite(x, y + 0x14, HANDLE_FRAMES, SPRITE_DIFFICULTY, alpha);

    for (i = 0; i < stars / 2; i++) {
        draw_fading_sprite(x + i * 0xC + 4, y + 0x1C, HANDLE_ICONS, SPRITE_STAR, alpha);
    }
    if (stars & 1) {
        draw_fading_sprite(x + i * 0xC + 4, y + 0x1C, HANDLE_ICONS, SPRITE_HALF_STAR, alpha);
    }
}

/* Draws the prizes, or each player's wins. Same as the original, except for Peak to Peak. */
RECOMP_PATCH void drawCharacterSelectCoursePlayerStatsPanel(CharacterSelectCourseWidgetActor* panel) {
    s32 row = gRaceCourseIndex.signedValue;
    s16 x = panel->x;
    s16 y = panel->y;
    s32 i;

    if (gPlayerCount != 1) {
        draw_frame_sprite(x, y, SPRITE_RESULTS_TITLE, 0);
        draw_frame_sprite(x, y + 0x10, SPRITE_RESULTS, 0);
        for (i = 0; i < RACE_PLAYER_COUNT; i++) {
            draw_number(x + 0x40, y + 0x10 + i * 8, gRacePlayers[i].unk18, 2, FULL_ALPHA);
        }
        return;
    }
    draw_frame_sprite(x, y, SPRITE_PRIZES_LEFT, 0);
    draw_frame_sprite(x + 0x30, y, SPRITE_PRIZES_RIGHT, 0);
    if (is_peak_to_peak_row(row)) {
        draw_number(x + 0x14, y + 0x2A, race_results_best_score(), 5, FULL_ALPHA);
        for (i = 0; i < 3; i++) {
            draw_number(x + 0x28, y + 9 + i * 8, race_results_prize(i), 5, FULL_ALPHA);
        }
        return;
    }
    draw_number(x + 0x14, y + 0x2A, gGameSaveDataBuffer[0].highScores[course_list(gHighestUnlockedCourse)[row] + 1], 5,
                FULL_ALPHA);
    for (i = 0; i < 3; i++) {
        const u8* prize = &gCharacterSelectCourseMedalScoreThresholds[(row * 3 + i) * 2];

        draw_number(x + 0x28, y + 9 + i * 8, (prize[0] << 8) | prize[1], 5, FULL_ALPHA);
    }
}

static void draw_peak_to_peak_text(s16 x, s16 y, u16 alpha) {
    static char question[] = "{RACE THESE\n}0 {COURSES?";

    if (gCharacterSelectCourseCursorState.submenuState < SUBMENU_ASKING) {
        draw_text(x, y, "}STICK {CHOOSE\n}Z {ON - OFF\n}R {GRAB TO\n  MOVE IT\n      }RACE", alpha);
        return;
    }
    if (course_setup_length() == 1) {
        draw_text(x, y, "{RACE THIS\n}1 {COURSE?", alpha);
        return;
    }
    question[13] = '0' + course_setup_length();
    draw_text(x, y, question, alpha);
}

/* Draws the text about a course. Same as the original, except for Peak to Peak. */
RECOMP_PATCH void drawCharacterSelectCourseNamePopup(CharacterSelectCourseWidgetActor* popup) {
    s32 row = gRaceCourseIndex.signedValue;

    if (is_peak_to_peak_row(row)) {
        draw_peak_to_peak_text(popup->x, popup->y, popup->sprite.index);
    } else {
        drawMenuGlyphScript(popup->x, popup->y, gCharacterSelectCourseNameText[row], 1, popup->sprite.index, 0);
    }
    if (popup->transition.bytes.state == 2) {
        drawMenuSprite(popup->x + 0x60, popup->y + 0x40, getRelocatableHeapBlockBase(gAssetHandles[HANDLE_ICONS]),
                       SPRITE_BUTTON + (popup->transition.bytes.timer >= 8), FULL_SIZE, FULL_SIZE, 0, 0);
    }
}

/* Runs when the last of the game's pictures is created. */
RECOMP_HOOK("initCharacterSelectCourseExitPreviewPanel") void before_init_exit_picture(void) {
    if (offered) {
        course_setup_create_picture();
    }
}
