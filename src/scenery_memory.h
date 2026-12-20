#ifndef SCENERY_MEMORY_H
#define SCENERY_MEMORY_H

#include "common.h"

/* Forgets every buffer. Call when a race has loaded. */
void scenery_memory_reset(void);

/* Between these two calls, blocks the game allocates come from mod memory and belong to this course. */
void scenery_memory_begin(s32 course_id);
void scenery_memory_end(void);

/* Lets a course's buffers be used again. Call when its scenery has been removed. */
void scenery_memory_release(s32 course_id);

/* Returns the buffer for a handle, or NULL if the handle is one of the game's own. */
void* scenery_memory_find(s32 handle);

#endif
