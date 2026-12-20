# Progress

The mod will be called **Peak to Peak**. Rename it at the end (title, id, file name, course select entry).

Goal: all nine race courses played back to back as one lap.

**Change of plan (2026-12-19):** the lift is now the link between courses. Every course keeps its lift, and riding it
takes you to the top of the next course. Originally only Ninja Land was going to have a lift.

## Build

```
make
RecompModTool mod.toml build
```

Output: `build/snowboardkids_long_single_level.nrm`. `RecompModTool` is in the recomp's `tools` folder, not in this repo.

## Done

- **Step 1: no lift ride.** Tested on Rookie Mt., then removed in step 3 because the lift is now the link.
- **Step 2: all nine courses in memory.** When a normal race starts, all nine courses are loaded into the extra memory
  mods get, and the race runs from those copies. If any course fails its check, the mod switches itself off for the
  race. Tested on two courses, including quitting and restarting.
- **Step 3: the lift goes to the next course.** Every racer has their own current course. Racers, items and cameras use
  the right course, and racers on different courses cannot see, hit or block each other. A lap is all nine courses, and
  the race finishes at the bottom of the last one. Race positions cover the whole lap. Tested in-game.
- **Step 4: scenery on every course.** Signs, item boxes, coins, hazards, moving textures and lift gates appear when the
  first racer reaches a course and are removed when the last one leaves. Coming back to a course resets its coins. Tested in-game.
- **Step 5: fog, music and view distance.** Each view uses the fog and view distance of the course it shows. The music
  follows player 1. It fades out during the lift ride and fades in on the next course (`src/course_music.c`). Tested in-game.
- **Progress meter fix.** The meter at the side shows the course player 1 is on, instead of squeezing in all nine. Racers
  ahead on later courses wait at the bottom, and racers behind on earlier ones at the top. Tested in-game.
- **Step 7a: Peak to Peak on the course select screen.** It is its own entry under the last course, with a picture made of
  all nine course pictures (`src/course_select.c`). Normal courses race as they do without the mod. Label
  letters are cut from the game's own labels. Tested in-game.
- **Course names.** The name banner from the start of a race also appears when a player arrives on a new course, in their own
  view (`src/course_banner.c`). Tested in-game.
- **Step 7b: choose the courses.** Opening Peak to Peak lets player 1 switch courses on or off and swap them around in the
  picture (`src/course_setup.c`). The choice lasts until the game is closed. Tested in-game.
- The name banner sits lower, just under the item boxes. Tested in-game.
- **Step 6: results.** Peak to Peak no longer changes a course's records, cups or unlocks (`src/race_results.c`). The prize is
  the total for the chosen courses, up to 30,000. The prize record shown is the best since the game was opened. Tested in-game.

## Next

Each step is built and tested in-game before the next one.

- **Step 7c:** remember the chosen courses and the prize record in the save file. `GameSaveData.reserved` has 8
  unused bytes that the game already saves.
- Rename the mod to Peak to Peak, then do a full run of all nine courses.

## Design

- **Why not one giant mesh?** Course positions are 16-bit values shifted left by 17, which already fills the game's
  32-bit coordinates. Extra memory does not change that: it is a limit of the number format used by the models, physics,
  cameras and items. So courses stay separate.
- **Where they connect:** the lift is one player state (mode 7), whose last state places the racer at the top of the
  current course and adds a lap. `src/long_level.c` moves the racer to the next course just before that, and only lets
  the lap count after the ninth course.
- **Course contexts:** the game has one global current course (`gRaceCourseIndex` plus surface pointers). It is swapped
  while each racer, object or view is handled, then swapped back. Objects remember the course they were created on.
- **Extra memory:** `src/courses.c`. Unpacked, the nine courses do not fit in the game's own 1.75 MB of race memory.
  `getRelocatableHeapBlockBase`, which game code uses to find loaded data, returns our copies instead. The renderer
  must be told to read that memory (`gEXSetRDRAMExtended`).
- **Scenery:** the game's own setup function is run again for each course in use. Its position buffers come from mod
  memory (`src/scenery_memory.c`). The game allows 100 objects and 76 particles, so the two share unused slots.
- **Course select entry:** the screen keeps a list of course ids, with room for one more. Peak to Peak is added as id 20,
  which is swapped for the first chosen course plus a "Peak to Peak is on" flag before the race loads.
- **Same racers throughout:** racers are moved between courses, never recreated, so items, coins and score carry over.

Course order (ids): Rookie Mt. 9, Big Snowman 0, Sunset Rock 1, Night Highway 2, Grass Valley 3, Dizzy Land 4,
Quicksand Valley 5, Silver Mt. 6, Ninja Land 8, then back to the start. Id 7 (Animal Land) is the trick course and is
not used. This is the order until the player changes it.

## Known bugs and limits

- US version only: the course locations are for the US ROM.
- Scenery that reacts to the lap number (the aircraft on Grass Valley and Silver Mountain) only does its first-lap part.
- In split screen the music follows player 1 only.
- An item effect still running when its owner changes course can disappear from view early.
- Sounds from other courses may be heard, because sound only looks at distance.

## Game functions we touched

| Function | How | What it does in the game |
| --- | --- | --- |
| `loadRaceCourseAssets` | hooks (before and after) | Loads the chosen course when a race starts |
| `releaseMenuAssetHandles` | hook (before) | Frees loaded data when leaving a race or menu |
| `getRelocatableHeapBlockBase` | patch | Returns where a block of loaded data is in memory |
| `appendViewportDisplayLists` | hook (before) | Builds the drawing commands for every player's view |
| `dispatchRacePlayerMode07CourseObject` | hooks (before and after) | Runs the current state of the lift ride |
| `updateRacePlayer`, `updateRacePlayerPostUpdate` | hooks (before and after) | Update one racer |
| `updateRacePlayerFinalLapStatus` | patch | Finishes the race for a racer |
| `resolveRacePlayerBodyCollisions` | patch | Pushes touching racers apart |
| `updateRacePlayerRankings`, `getRacePlayerRankingProgress` | hooks (before and after) | Work out race positions |
| `allocRelocatableHeapBlock` | patch | Reserves a block of the game's memory |
| `MusSetMasterVolume` | hook (after) | Sets the music and sound effect volume |
| `updateRaceCameras` | patch | Moves each racer's camera. The mod also updates music and view distance here |
| `createCallbackTask`, `createCallbackTaskPreservingArgs` | hook (before) | Create an object such as an item or lift chair |
| `initRaceCourseSceneTasks` | hooks (before and after) | Creates a course's scenery. The mod also calls it for later courses |
| `updateCallbackTasks`, `updateCallbackTasksWithMinPriority`, `updateRemainingCallbackTasks` | patch | Run every object each frame |
| `runRenderCallbacks` | patch | Draws a list of things in the current view |
| `initCharacterSelectCourseMenuFrom...` (`RaceTypeSelect`, `Race`, `PlayerSelect`) | hook (before) | Open the course select screen |
| `updateCharacterSelectCourseMenu` | hook (before) | Moves the cursor on that screen |
| `handleCharacterSelectCourseSelection`, `fadeOutCharacterSelectCourseMenu` | hook (after) | Leave that screen, backwards or to the race |
| `initCharacterSelectUnlockedCourseList`, `initCharacterSelectCourseListCursor` | hooks (before and after) | Set the row spacing |
| `initCharacterSelectCourseExitPreviewPanel` | hook (before) | Creates the last picture. The mod adds its own here |
| `drawCharacterSelectCourseListOptions` | patch | Draws the list of courses |
| `drawCharacterSelectCourseStatsBadge` | patch | Draws a course's length and difficulty |
| `drawCharacterSelectCoursePlayerStatsPanel` | patch | Draws the prizes, or each player's wins |
| `drawCharacterSelectCourseNamePopup` | patch | Draws the text about a course |
| `updateCharacterSelectCourseSubmenu` | hook (before) | Handles the A and B buttons while a course is open |
| `updateRaceResultsFlow` | hooks (before and after) | Saves the result when a race ends |
| `initRaceUiPrizePayout` | hooks (before and after) | Works out the prize money |
