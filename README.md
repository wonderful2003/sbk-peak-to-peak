# Snowboard Kids: Recompiled Mod Template

This is a Snowboard Kids: Recompiled test mod. It has a basic build system, modding headers, sample code, and a
`mod.toml` config for building an `.nrm` mod package.

The sample mod patches the race item flow so player one starts with an umbrella and speed fan, then refills those
items shortly after they are used. The umbrella occupies the red weapon slot and has three shots; the fan occupies
the blue item slot.

## Writing mods

See [the N64: Recompiled modding documentation](https://hackmd.io/fMDiGEJ9TBSjomuZZOgzNg) for an explanation of the
modding framework, including how to write function patches and perform interop between different mods.

## Tools

You'll need to install `clang` and `make` to build this template.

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

This produces `build/snowboardkids_mod_template.nrm`. On macOS, the Makefile automatically prefers Homebrew LLVM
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

This template was adapted from the Snowboard Kids 2: Recompiled mod template and sonicdcer's N64 recomp mod template
work.
