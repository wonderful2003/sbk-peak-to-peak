#ifndef COURSES_H
#define COURSES_H

#include "common.h"

/* True while a normal race is using the mod's own copies of the courses. */
s32 courses_are_active(void);

/* Makes the whole game treat this as the current course, until it is changed again. */
void courses_set_current(s32 course_id);

#endif
