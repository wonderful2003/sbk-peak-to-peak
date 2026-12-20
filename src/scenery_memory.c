/*
 * Memory for the scenery of several courses at once.
 *
 * Scenery keeps its positions in blocks whose handles are stored in fixed slots, one set for the whole
 * game. A second course would overwrite the first one's handles and could fill the game's heap, so
 * these blocks come from mod memory instead and the slots are put back afterwards.
 */
#include "scenery_memory.h"

#include "modding.h"
#include "recomputils.h"

#include "game/engine/asset_manager.h"

/* The slots in gAssetHandles that scenery uses. */
#define FIRST_SLOT 0x21
#define SLOT_COUNT 8

#define BUFFER_COUNT 64
/* Handles from here up are ours. The game's own go up to 0x4F. */
#define FIRST_HANDLE 0x1000

#define NO_COURSE -1

#define GAME_HEAP_SIZE 0x1C0000

typedef struct {
    u8* memory;
    u32 size;
    s32 course_id; /* NO_COURSE when not in use. */
} Buffer;

/* Copied from snowboardkids-decomp/src/engine/relocatable_heap.c, which does not share it. */
typedef struct RelocatableHeapBlock {
    struct RelocatableHeapBlock* prev;
    struct RelocatableHeapBlock* next;
    u8* start;
    s32 size;
    u8 index;
    u8 status;
} RelocatableHeapBlock;

extern RelocatableHeapBlock gRelocatableHeapBlockListHead;
extern u8* gRelocatableHeapNextFreeAddress;
extern u8 gRelocatableHeapStart[];
RelocatableHeapBlock* acquireRelocatableHeapBlockMetadata(void);
void updateRelocatableHeapNextFreeAddress(void);

static Buffer buffers[BUFFER_COUNT];
static s32 buffer_count;
static s32 current_course = NO_COURSE;
static s16 saved_slots[SLOT_COUNT];

void scenery_memory_release(s32 course_id) {
    s32 i;

    for (i = 0; i < buffer_count; i++) {
        if (buffers[i].course_id == course_id) {
            buffers[i].course_id = NO_COURSE;
        }
    }
}

void scenery_memory_reset(void) {
    s32 i;

    for (i = 0; i < buffer_count; i++) {
        buffers[i].course_id = NO_COURSE;
    }
    current_course = NO_COURSE;
}

void scenery_memory_begin(s32 course_id) {
    s32 i;

    for (i = 0; i < SLOT_COUNT; i++) {
        saved_slots[i] = gAssetHandles[FIRST_SLOT + i];
    }
    current_course = course_id;
}

void scenery_memory_end(void) {
    s32 i;

    for (i = 0; i < SLOT_COUNT; i++) {
        gAssetHandles[FIRST_SLOT + i] = saved_slots[i];
    }
    current_course = NO_COURSE;
}

void* scenery_memory_find(s32 handle) {
    s32 index = handle - FIRST_HANDLE;

    return index >= 0 && index < buffer_count ? buffers[index].memory : NULL;
}

/* Buffers are never freed, only reused, because the renderer may still be reading last frame's. */
static s32 alloc_buffer(u32 size) {
    u8* memory;
    s32 i;

    for (i = 0; i < buffer_count; i++) {
        if (buffers[i].course_id == NO_COURSE && buffers[i].size >= size) {
            buffers[i].course_id = current_course;
            return FIRST_HANDLE + i;
        }
    }
    memory = buffer_count < BUFFER_COUNT ? recomp_alloc(size + 0xF) : NULL;
    if (memory == NULL) {
        return -1;
    }
    buffers[buffer_count].memory = (u8*)(((u32)memory + 0xF) & ~0xF);
    buffers[buffer_count].size = size;
    buffers[buffer_count].course_id = current_course;
    return FIRST_HANDLE + buffer_count++;
}

/* Reserves a block of the game's memory. Same as the original, except while scenery is being set up. */
RECOMP_PATCH s16 allocRelocatableHeapBlock(s32 size) {
    RelocatableHeapBlock* node;
    RelocatableHeapBlock* block;
    u8* start = NULL;
    u32 aligned_size = ((u32)(size + 0xF) >> 4) * 0x10;

    if (current_course != NO_COURSE) {
        s32 handle = alloc_buffer(aligned_size);

        if (handle >= 0) {
            return handle;
        }
    }

    /* Look for a gap between two blocks. */
    node = gRelocatableHeapBlockListHead.next;
    while (node != NULL && node->next != NULL) {
        if ((u32)(node->next->start - node->start) - node->size >= aligned_size) {
            start = node->start + node->size;
            break;
        }
        node = node->next;
    }

    /* No gap, so use the end of the heap. */
    if (start == NULL) {
        if ((u32)(gRelocatableHeapNextFreeAddress + aligned_size - gRelocatableHeapStart) > GAME_HEAP_SIZE) {
            return -1;
        }
        start = gRelocatableHeapNextFreeAddress;
        if (node == NULL) {
            node = &gRelocatableHeapBlockListHead;
        }
    }

    block = acquireRelocatableHeapBlockMetadata();
    if (block == NULL) {
        return -1;
    }
    block->prev = node;
    block->next = node->next;
    if (node->next != NULL) {
        node->next->prev = block;
    }
    node->next = block;
    block->start = start;
    block->size = aligned_size;
    updateRelocatableHeapNextFreeAddress();
    return block->index;
}
