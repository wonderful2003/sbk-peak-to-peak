#ifndef COURSE_MUSIC_H
#define COURSE_MUSIC_H

#include "common.h"

/* Call when a race has loaded. */
void course_music_start(s32 course_id);

/* Call every frame with the course whose music should play. Fades from the old music to the new. */
void course_music_update(s32 course_id);

#endif
