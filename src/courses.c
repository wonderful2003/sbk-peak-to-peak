/*
 * Keeps all nine race courses in memory at once.
 *
 * The game only has room for one course, so the copies here live in the extra memory that mods get.
 * The game finds course data through getRelocatableHeapBlockBase, which is redirected to the copies.
 */
#include "courses.h"

#include "course_select.h"
#include "long_level.h"
#include "modding.h"
#include "recomputils.h"
#include "scenery_memory.h"

#include "game/engine/asset_manager.h"
#include "game/engine/relocatable_heap.h"
#include "game/engine/system_runtime.h"
#include "game/race/motion/race_motion.h"
#include "game/race/race_state.h"

/* Asset handles that loadRaceCourseAssets fills in. */
#define HANDLE_GRAPHICS 0x8
#define HANDLE_MODELS 0x9
#define HANDLE_SURFACES 0x1B
#define HANDLE_SPRITES 0x1D

/* A packed asset starts with its unpacked size (4 bytes) and a flag byte, followed by the data. */
#define PACKED_HEADER_SIZE 5

/* Unpacking can run a few bytes past the end of the output. */
#define UNPACK_PADDING 0x40

typedef struct {
    u32 start;
    u32 end;
} RomRange;

/* Where each course is stored in the US ROM. From snowboardkids-decomp/config/courses. */
typedef struct {
    RomRange graphics;
    RomRange models;
    RomRange surfaces;
    RomRange sprites;
} CourseRom;

typedef struct {
    u8* graphics;
    u8* models;
    u8* surfaces;
    u8* sprites;
} Course;

typedef struct {
    u8* start;
    u8 pad[0x10];
} HeapBlock;

extern HeapBlock gRelocatableHeapBlockStartAliases[];
extern Gfx* gRegionAllocPtr;
extern u8 gTrainingCourseLesson;

static const CourseRom course_roms[RACE_COURSE_COUNT] = {
    [RACE_COURSE_BIG_SNOWMAN] = { { 0x0E35C0, 0x0EC9A0 }, { 0x163410, 0x171480 }, { 0x21D9D0, 0x222500 }, { 0x1EC0F0, 0x1EC4A0 } },
    [RACE_COURSE_SUNSET_ROCK] = { { 0x0EC9A0, 0x0F6160 }, { 0x171480, 0x17D220 }, { 0x222500, 0x2274A0 }, { 0x1EC4A0, 0x1EC810 } },
    [RACE_COURSE_NIGHT_HIGHWAY] = { { 0x0F6160, 0x0FEDA0 }, { 0x17D220, 0x186910 }, { 0x2274A0, 0x22AE50 }, { 0x1EC810, 0x1ECD00 } },
    [RACE_COURSE_GRASS_VALLEY] = { { 0x0FEDA0, 0x10AAB0 }, { 0x186910, 0x197490 }, { 0x22AE50, 0x2308E0 }, { 0x1ECD00, 0x1ED910 } },
    [RACE_COURSE_DIZZY_LAND] = { { 0x10AAB0, 0x118670 }, { 0x197490, 0x1A5620 }, { 0x2308E0, 0x2349E0 }, { 0x1ED910, 0x1EDC80 } },
    [RACE_COURSE_QUICKSAND_VALLEY] = { { 0x118670, 0x125C90 }, { 0x1A5620, 0x1B3160 }, { 0x2349E0, 0x23A7D0 }, { 0x1EDC80, 0x1EE060 } },
    [RACE_COURSE_SILVER_MOUNTAIN] = { { 0x125C90, 0x131A90 }, { 0x1B3160, 0x1C24B0 }, { 0x23A7D0, 0x23E9D0 }, { 0x1EE060, 0x1EEEA0 } },
    [RACE_COURSE_NINJA_LAND] = { { 0x1384B0, 0x13F3B0 }, { 0x1C9630, 0x1D3070 }, { 0x23FCC0, 0x241160 }, { 0x1EEEA0, 0x1EF1D0 } },
    [RACE_COURSE_ROOKIE_MOUNTAIN] = { { 0x13F3B0, 0x145380 }, { 0x1D3070, 0x1D82B0 }, { 0x241160, 0x2427D0 }, { 0x1EF1D0, 0x1EF530 } },
};

static Course courses[RACE_COURSE_COUNT];
static s32 load_attempted;
static s32 load_succeeded;
static s32 active;

s32 courses_are_active(void) {
    return active;
}

void courses_set_current(s32 course_id) {
    gRaceCourseIndex.signedValue = course_id;
    /* Points the game at this course's surface tables. */
    initRaceCourseSurfaceData();
}

static s32 is_peak_to_peak_race(void) {
    return peak_to_peak_is_selected() && gRaceSplitscreenMode == 0 && gTrainingCourseLesson == 0 &&
           gRaceDemoPlaybackEnabled == 0;
}

/* The game's memory transfers and the renderer need addresses that are a multiple of 16. */
static u8* alloc_aligned(u32 size) {
    u8* memory = recomp_alloc(size + 0xF);

    return memory == NULL ? NULL : (u8*)(((u32)memory + 0xF) & ~0xF);
}

static u8* load_raw(const RomRange* rom) {
    u32 size = rom->end - rom->start;
    u8* output = alloc_aligned(size);

    if (output != NULL) {
        dmaReadRom(rom->start, output, size);
    }
    return output;
}

static u8* load_packed(const RomRange* rom, u32* unpacked_size) {
    u32 packed_size = rom->end - rom->start;
    /* Freed afterwards, so keep the pointer recomp_alloc returned. */
    u8* memory = recomp_alloc(packed_size + 0xF);
    u8* packed = (u8*)(((u32)memory + 0xF) & ~0xF);
    u8* output;

    if (memory == NULL) {
        return NULL;
    }
    dmaReadRom(rom->start, packed, packed_size);
    *unpacked_size = *(u32*)packed;
    output = alloc_aligned(*unpacked_size + UNPACK_PADDING);
    if (output != NULL) {
        decompressHuffmanAssetPayload(packed[4], packed + PACKED_HEADER_SIZE, output, *unpacked_size);
    }
    recomp_free(memory);
    return output;
}

/* The surface data is three counted tables in a row, which must add up to exactly the unpacked size. */
static s32 are_surfaces_valid(s32 course_id, const u8* surfaces, u32 size) {
    u32 offset = 0;
    u32 coord_count;
    u32 face_count;
    u32 surface_count;

    coord_count = *(const u16*)(surfaces + offset);
    offset += sizeof(u16) + coord_count * sizeof(Vec3s);
    if (offset + sizeof(u16) > size) {
        return FALSE;
    }
    face_count = *(const u16*)(surfaces + offset);
    offset += sizeof(u16) + face_count * sizeof(RaceCourseSurfaceFace);
    if (offset + sizeof(u16) > size) {
        return FALSE;
    }
    surface_count = *(const u16*)(surfaces + offset);
    offset += sizeof(u16) + surface_count * sizeof(RaceCourseSurface);

    return offset == size && (s32)surface_count == gRaceCourseStartEntries[course_id].maxSurfaceIndex + 1;
}

static s32 load_course(s32 course_id) {
    const CourseRom* rom = &course_roms[course_id];
    Course* course = &courses[course_id];
    u32 size;
    u32 surfaces_size;

    course->graphics = load_raw(&rom->graphics);
    course->models = load_packed(&rom->models, &size);
    course->surfaces = load_packed(&rom->surfaces, &surfaces_size);
    course->sprites = load_packed(&rom->sprites, &size);

    return course->graphics != NULL && course->models != NULL && course->surfaces != NULL &&
           course->sprites != NULL && are_surfaces_valid(course_id, course->surfaces, surfaces_size);
}

/* Loads once, the first time a race starts, and keeps the courses until the game closes. */
static s32 load_all_courses(void) {
    s32 i;

    if (load_attempted) {
        return load_succeeded;
    }
    load_attempted = TRUE;
    for (i = 0; i < RACE_COURSE_COUNT; i++) {
        if (i != RACE_COURSE_ANIMAL_LAND && !load_course(i)) {
            recomp_printf("[One Long Level] course %d failed to load\n", i);
            return FALSE;
        }
    }
    load_succeeded = TRUE;
    recomp_printf("[One Long Level] all courses loaded\n");
    return TRUE;
}

/* The game is about to load a course into its own memory, so make sure it is not given ours. */
RECOMP_HOOK("loadRaceCourseAssets") void before_load_race_course(void) {
    active = FALSE;
}

/* The game has just loaded the chosen course. Switch to our copy of it. */
RECOMP_HOOK_RETURN("loadRaceCourseAssets") void after_load_race_course(void) {
    active = is_peak_to_peak_race() && load_all_courses();
    if (active) {
        courses_set_current(gRaceCourseIndex.signedValue);
        long_level_start();
    }
}

/* Leaving the race. Runs before the game frees its own copy. */
RECOMP_HOOK("releaseMenuAssetHandles") void before_release_assets(void) {
    active = FALSE;
}

/* Returns where a block of loaded data is. The last line is all the original does. */
RECOMP_PATCH void* getRelocatableHeapBlockBase(s32 handle) {
    void* scenery = scenery_memory_find(handle);

    if (scenery != NULL) {
        return scenery;
    }
    if (active && handle >= 0) {
        Course* course = &courses[gRaceCourseIndex.signedValue];

        if (handle == gAssetHandles[HANDLE_GRAPHICS]) {
            return course->graphics;
        }
        if (handle == gAssetHandles[HANDLE_MODELS]) {
            return course->models;
        }
        if (handle == gAssetHandles[HANDLE_SURFACES]) {
            return course->surfaces;
        }
        if (handle == gAssetHandles[HANDLE_SPRITES]) {
            return course->sprites;
        }
    }
    return gRelocatableHeapBlockStartAliases[handle].start;
}

/* Runs at the start of each frame's drawing. Lets the renderer read the extra memory used by mods. */
RECOMP_HOOK("appendViewportDisplayLists") void before_append_viewports(void) {
    gEXEnable(gRegionAllocPtr++);
    gEXSetRDRAMExtended(gRegionAllocPtr++, 1);
}
