# Final Mutiny

Final Mutiny is a native PC port of No Mercy (Nintendo 64) for Linux and Windows, built on
[LibUltraShip](https://github.com/Kenix3/libultraship) from the game's decompiled C source.

It is not an emulator. An emulator pretends to be the Nintendo 64 and runs the cartridge's machine code. Final Mutiny
takes the game's own C code from the decompilation ([wwf-no-mercy](https://github.com/soulsdweeb212/wwf-no-mercy)),
compiles it for the PC, and runs it there directly.

**Status:** groundwork. Nothing is playable yet. At this stage the program only finds your ROM and checks it.

## No game data included

This repository contains no ROM data, graphics, models, sounds or music from the game, and it never will. To use it
you must supply your own legally obtained copy of the game's ROM; the port reads it at run time, on your machine. Do
not open issues or pull requests that contain game data.

Final Mutiny is a fan project. It is not affiliated with or endorsed by THQ, AKI Corporation, Nintendo, WWE or any
other rights holder of the game. All trademarks belong to their owners.

## The supported ROM

Only one version of the game is supported: the North American release, 32 MiB, with the SHA-1 checksum
`91cee3d096f4a76644d8b35b9aead6448909abd1`. To see your file's checksum, run `sha1sum yourgame.z64`.

ROM dumps come in three byte orders, usually named `.z64`, `.n64` and `.v64`. The program accepts all three: it turns
the file into `.z64` order in memory, then checks the checksum.

## Building (Linux, or WSL on Windows)

These steps were written on Ubuntu 24.04. Later steps add LibUltraShip and its libraries, and this list will grow.

### Step 1: install the tools

```
sudo apt update
sudo apt install git build-essential gdb cmake ninja-build
```

This installs git, the C compiler (GCC), the build tools (CMake and Ninja) and the debugger (gdb).

### Step 2: get the code

The port is built from two repositories, side by side in one folder:

- **final-mutiny** (this repository): the port.
- **source**: the decompilation, the game's own C code. Later steps compile the game's C straight from this folder;
  for now the build only looks there for your ROM.

```
mkdir no-mercy-port
cd no-mercy-port
git clone https://github.com/soulsdweeb212/final-mutiny.git
git clone https://github.com/soulsdweeb212/wwf-no-mercy.git source
```

To keep the decompilation somewhere else, add `-DFM_DECOMP_DIR=/path/to/it` to the `cmake --preset` command in step 4.

### Step 3: put your ROM in place

Copy your ROM into the decompilation's folder under the name `baserom.z64`:

```
cp /path/to/yourgame.z64 source/baserom.z64
```

The decompilation's `.gitignore` lists that name, so git never adds it to a commit.

### Step 4: build and test

From here on, every command runs in the `final-mutiny` folder:

```
cd final-mutiny
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The first command, *configure*, sets up the build folder `build/debug` and says whether it found your ROM. The second
compiles everything. The third runs the tests:

| Test | What it checks | Needs the ROM |
| :-- | :-- | :-- |
| `sha1` | The checksum code gives the known answers for four standard inputs. | no |
| `rom_order` | A made-up image is recognised in all three byte orders with the same checksum, and is refused because it is not the game. A wrong first word, a too-small file and one changed byte are caught. | no |
| `rom_check` | Your ROM is accepted. Copies of it in `.n64` and `.v64` order, made in memory, are accepted with the same checksum. A copy with one changed byte is refused. No copy is ever written to disk. | yes; listed as skipped without it |

### Step 5: run

```
./build/debug/final-mutiny
```

The program prints the ROM's size, byte order, internal name and checksum, and whether it is the supported one. It looks
for the ROM in this order: the first argument (`./build/debug/final-mutiny /path/to/yourgame.z64`), the `FM_ROM`
environment variable, `baserom.z64` in the current folder, then `baserom.z64` in the decompilation's folder.

It ends with exit code 0 for the supported ROM, 1 when no ROM is found or the file is not an N64 ROM, and 2 for an N64
ROM that is not the supported one.

### Build presets

A *preset* is a named set of build settings, kept in `CMakePresets.json`. Each one builds into its own folder,
`build/<preset>`. Use the same name in all three commands: `cmake --preset NAME`, `cmake --build --preset NAME` and
`ctest --preset NAME`.

| Preset | What it builds |
| :-- | :-- |
| `debug` | No optimisation and full debug information. Use this one while working on the code. |
| `relwithdebinfo` | Optimised and still debuggable. |
| `asan` | `debug` with AddressSanitizer and UndefinedBehaviorSanitizer, which report memory errors and undefined behaviour as the program runs. |

### Debugging in an editor

**VS Code** (connected to WSL): open the `final-mutiny` folder and install the C/C++ and CMake Tools extensions it
suggests. In the Run and Debug view, pick "Debug Final Mutiny" and press F5: VS Code builds the program and starts it
under the debugger. The first time, CMake Tools asks for a configure preset: pick Debug. F7 only builds.

**Visual Studio 2022**: install the "Linux and embedded development with C++" workload, open the `final-mutiny`
folder, and pick the WSL target in the toolbar. Visual Studio uses the same presets, and debugs with gdb inside WSL.

## Licence

The code in this repository is MIT licensed (see [LICENSE](LICENSE)). Parts of it are adapted from
[Turnbuckle Dive](https://github.com/soulsdweeb212/turnbuckle-dive), a LibUltraShip port of WCW/nWo Revenge (MIT,
Copyright (c) 2026 soulsdweeb212); each such file says so at its top.

In later steps the program compiles the game's C from the decompilation, which is licensed under the GNU GPL version
3. A program built with it, including any release, is distributed under the terms of the GPL version 3, with the
source of both repositories public.
