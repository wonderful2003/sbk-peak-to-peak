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

## Next
