# One Long Level: progress

Goal: all nine race courses played back to back as one lap. The only lift is at the end of Ninja Land,
and it takes players back to the start of the first course.

## Build

```
make
RecompModTool mod.toml build
```

Output: `build/snowboardkids_long_single_level.nrm`. `RecompModTool` is in the recomp's `tools` folder, not in this repo.

## Done

- **Step 1: no lift ride.** In normal races (not training, demos, skill games or time attack), reaching the lift puts
  the player straight back at the top of the same course. Tested on Rookie Mt.: lap count, steering, CPU racers and the
  finish all work. Ninja Land keeping its lift is untested, because it is not unlocked on the test save.

- **Step 2: all nine courses in memory.** When a normal race starts, all nine courses are loaded into the extra memory
  mods get, and the race runs from those copies. Nothing should look different. If any course fails its check, the mod
  switches itself off for the race. Tested on two courses, including quitting and restarting.

## Next

Each step is built and tested in-game before the next one.

3. Give every racer their own current course. At the end of a course, they move to the top of the next one. Swap the
   course while updating each racer and drawing each view. Racers on different courses must not collide or be drawn
   together. Only Ninja Land's lift adds a lap.
4. Rankings and progress meter: compare lap, then course, then position on the course.
5. Scenery, item boxes, coins and hazards for every course, not just the starting one. The game allows 100 tasks of
   the type these use, which is too few for nine courses at once, so create them only for courses in use.
6. Finish line only on Ninja Land on the last lap.
7. Remove the leftover lift gates on the other eight courses.
8. Per-course extras: music, fog and sky colour, Silver Mountain's special viewport.

## Design

- **Why not one giant mesh?** Course positions are 16-bit values shifted left by 17, which already fills the game's
  32-bit coordinates. Extra memory does not change that: it is a limit of the number format used by the models, physics,
  cameras and items. So courses stay separate, and the change of course is a cut.
- **Where they connect:** the lift. It is one player state (mode 7), whose last state places the player at the top of
  the course and adds a lap.
- **Extra memory:** unpacked, the nine courses do not fit in the game's own 1.75 MB of race memory.
  `getRelocatableHeapBlockBase`, which game code uses to find loaded data, returns our copies instead. The renderer
  must be told to read that memory (`gEXSetRDRAMExtended`).
- **Same racers throughout:** racers are moved between courses, never recreated, so race position, items, coins and
  score should carry over.
- **Main difficulty:** the game has one global current course (`gRaceCourseIndex`, asset handles 8, 9, 0x1B, 0x1D and
  the `gRaceCourseSurface*` pointers).

Course order (ids): Rookie Mt. 9, Big Snowman 0, Sunset Rock 1, Night Highway 2, Grass Valley 3, Dizzy Land 4,
Quicksand Valley 5, Silver Mt. 6, Ninja Land 8. Id 7 (Animal Land) is the trick course and is not used.

## Known bugs and limits

- US version only: the course locations are for the US ROM.
- The lift gate is still visible at the bottom of each course and no longer opens (step 7).
- Race records are saved as usual. Times made without the lift will be faster than normal ones.

## Game functions we touched

| Function | How | What it does in the game |
| --- | --- | --- |
| `dispatchRacePlayerMode07CourseObject` | hook (before) | Runs the current state of the lift ride |
| `initSpiralCourseObject` | patch (replaced) | Creates the lift chair that flies away at the top |
| `loadRaceCourseAssets` | hooks (before and after) | Loads the chosen course when a race starts |
| `releaseMenuAssetHandles` | hook (before) | Frees loaded data when leaving a race or menu |
| `getRelocatableHeapBlockBase` | patch (replaced) | Returns where a block of loaded data is in memory |
| `appendViewportDisplayLists` | hook (before) | Builds the drawing commands for every player's view |
