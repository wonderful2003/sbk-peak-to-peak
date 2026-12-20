/*
 * Fades between the music of two courses.
 *
 * The game can only play one piece of music at a time, so the old one fades out completely before the
 * new one is loaded and fades in.
 */
#include "course_music.h"

#include "modding.h"

#include "courses.h"
#include "game/audio/sound_manager.h"
#include "game/race/race_state.h"

/* What the game sets the music volume to whenever it starts a piece of course music. */
#define FULL_VOLUME 0x60FF
#define FADE_FRAMES 60
#define FADE_STEP (FULL_VOLUME / FADE_FRAMES)

/* Value of gPendingMusicCommand when nothing is waiting to start or stop. */
#define NO_COMMAND 0

extern u16 mus_master_volume_songs;
extern s32 gCurrentMusicSequenceBank;
extern s32 gPendingMusicCommand;
extern u16 gCourseMusicSequenceBanks[];

static s32 playing_course;
static s32 volume = FULL_VOLUME;

void course_music_start(s32 course_id) {
    playing_course = course_id;
    volume = FULL_VOLUME;
}

/* False during other music, such as the tune at the finish, which is left alone. */
static s32 is_course_music_playing(void) {
    return gCurrentMusicSequenceBank == gCourseMusicSequenceBanks[playing_course];
}

void course_music_update(s32 course_id) {
    u16 bank = gCourseMusicSequenceBanks[course_id];

    if (!is_course_music_playing()) {
        return;
    }
    if (bank != gCourseMusicSequenceBanks[playing_course]) {
        volume -= FADE_STEP;
        if (volume <= 0) {
            volume = 0;
            playing_course = course_id;
            requestMusicSequenceBank(bank);
        }
    } else if (gPendingMusicCommand == NO_COMMAND && volume < FULL_VOLUME) {
        volume += FADE_STEP;
        if (volume > FULL_VOLUME) {
            volume = FULL_VOLUME;
        }
    }
    mus_master_volume_songs = volume;
}

/* The game goes to full volume when new music starts. Keep it quiet until it has faded in. */
RECOMP_HOOK_RETURN("MusSetMasterVolume") void after_set_master_volume(void) {
    if (courses_are_active() && volume < FULL_VOLUME && is_course_music_playing()) {
        mus_master_volume_songs = volume;
    }
}
