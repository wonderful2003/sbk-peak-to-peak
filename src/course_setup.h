#ifndef COURSE_SETUP_H
#define COURSE_SETUP_H

#include "common.h"

/* How many courses Peak to Peak has. Always at least one. */
s32 course_setup_length(void);

/* The id of a course in Peak to Peak. Position 0 is the first one raced. */
s32 course_setup_course(s32 position);

/* The same course as a row of the course select list, which the game uses to look up its details. */
s32 course_setup_row(s32 position);

/* Lets player 1 change the courses. Call once per frame while Peak to Peak is open. */
void course_setup_edit(void);

/* Call on frames when Peak to Peak is not being changed. */
void course_setup_stop_editing(void);

/* Adds the picture of the courses to the course select screen. */
void course_setup_create_picture(void);

#endif
