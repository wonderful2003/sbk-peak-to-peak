# Peak to Peak

A mod for Snowboard Kids: Recompiled that joins all nine race courses into one long level.

- Pick **Peak to Peak** on the course select screen in Battle Race.
- Choose its courses on the picture: stick to move, Z to switch a course on or off, R to grab a course and move it.
- The lift at the bottom of each course takes you to the top of the next one. The race ends at the bottom of the last.
- The normal courses, and their records, are unchanged.

![Peak to Peak on the course select screen](docs/images/course-select.png)

| | |
| --- | --- |
| ![Choosing the courses and their order](docs/images/choose-courses.png) | ![The start of a race on Rookie Mt.](docs/images/race-start.png) |
| Choose the courses and their order | Start at the top of the first course |
| ![Riding the lift](docs/images/lift.png) | ![Arriving on Big Snowman](docs/images/next-course.png) |
| Ride the lift at the bottom | Arrive at the top of the next course |

It needs the US version of the game. The choice of courses resets when the game is closed.

To install, copy the `.nrm` file into the `mods` folder of Snowboard Kids: Recompiled.

How it works, and the game functions it changes, are in [docs/PROGRESS.md](docs/PROGRESS.md).

## Tools

You'll need to install `clang` and `make` to build this mod.

- On Windows, installing both with [Chocolatey](https://chocolatey.org/) is recommended. The packages are `llvm` and
  `make`. LLVM 19.1.0 does not support this MIPS target correctly, so install 18.1.8 instead.
- On Linux, install both with your distribution's package manager.
- On macOS, install both with Homebrew. Apple Clang cannot build the MIPS mod code.

On Linux and macOS, ensure that the `zip` utility is installed as well.

You'll also need a build of `RecompModTool` from the
[N64Recomp releases](https://github.com/N64Recomp/N64Recomp/releases), or one you build from that repository.

## Building

Initialize the pinned decompilation and symbol submodules after cloning:

```sh
git submodule update --init --recursive
```

Then build the mod code:

```sh
make
```

Package it by passing `mod.toml` and the build directory to `RecompModTool`:

```sh
RecompModTool mod.toml build
```

This produces `build/snowboardkids_peak_to_peak.nrm`. On macOS, the Makefile automatically prefers Homebrew LLVM
when it is installed; you can also override the toolchain explicitly with `CC` and `LD`.

## Updating Snowboard Kids symbols

Mods can target newer Snowboard Kids decompilation or symbol snapshots than the commits pinned by this repository.
To update the target:

1. Build N64Recomp and copy its `N64Recomp` executable to this repository's root.
2. Build the Snowboard Kids decompilation revision you want to target and copy its ELF to this repository's root.
3. Update the `snowboardkids-decomp` submodule to that same revision.
4. Run `N64Recomp generate_symbols.toml --dump-context` using a suitable symbol-generation config.
5. Replace `snowboardkids-recomp-syms/dump.toml` and `data_dump.toml` with the generated symbol dumps.
6. Build and package the mod. If packaging reports that a patched function does not exist in the original ROM, find
   the old function address in the previous map, locate that address in the new map, and update the hook name.

## Acknowledgements

Built from [snowboardkids-recomp-mod-template](https://github.com/cdlewis/snowboardkids-recomp-mod-template), which was adapted from the Snowboard Kids 2: Recompiled mod template and sonicdcer's N64 recomp mod template
work.
