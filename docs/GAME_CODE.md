# The game's code

Final Mutiny runs the game's own C code, compiled from the decompilation, not a rewrite of it. This page says where
that code comes from, how it is compiled, how the port and the game meet, how the game's variables get their values,
and how all of it is tested and stepped through. The game's display-list code is tested and shown by the asset viewer
([VIEWER.md](VIEWER.md)).

This page is adapted from Turnbuckle Dive's `docs/GAME_CODE.md` (MIT, Copyright (c) 2026 soulsdweeb212).

## Where it comes from

The game's C is in the decompilation, [wwf-no-mercy](https://github.com/soulsdweeb212/wwf-no-mercy), cloned beside this
repository as `source` (README, step 2). Its `port-groundwork` branch holds the game's PC code: on that branch the game
files that need a different version on a PC have one under `#ifdef TARGET_PC`, while the N64 build still makes the
original ROM byte for byte. The decompilation's `docs/port.md` explains how.

The build compiles the game's files in place from that folder; this repository keeps no copy of them. The folder is
`FM_DECOMP_DIR`, by default `../source`. Configure prints which case it found:

| Configure prints | Why |
| :-- | :-- |
| `Game code: compiled from ...` | The decompilation is there, on a branch with `include/port.h`, and the compiler is GCC or Clang. |
| `Game code: not built (no decompilation in ...)` | No `include/common.h` in `FM_DECOMP_DIR`. This is the case on CI. |
| `Game code: not built (... has no include/port.h ...)` | The decompilation is on a branch without the PC code, such as `main`: check out `port-groundwork`. |
| `Game code: not built (... has no port/game_vars.tsv ...)` | The branch is older than the map of the game's variables (below): update it. |
| `Game code: not built (no Python 3 ...)` | A small Python program writes the C of the game's variables. |
| `Game code: not built (... MSVC's options)` | Visual Studio's compiler, or clang-cl, which CMake also reports as MSVC. The game's settings are not written in their form yet. |

Without game code, `final-mutiny` only checks the ROM, and the tests that need game code are not built.

With game code, a second line is about the match program:

| Configure prints | Why |
| :-- | :-- |
| `Match: compiled from 1280 game files` | The number of files that the decompilation's `tools/port_filelist.py` lists. |
| a warning, `Match: not built. ...` | That tool could not list them, and its message follows. It reads data that the decompilation's `build.py` extracts from the ROM, so run that once. The other programs are built all the same. |

## What is compiled so far

Two libraries hold game files. `fm_game` has the few that `final-mutiny` and the asset viewer run. `fm_match`
(`cmake/match.cmake`) has all 1,280 that a match needs: those that a match reaches from its start, and all of overlay
4. CMake gets that list from the decompilation each time it configures, and configures again when a file that the list
depends on changes. No program plays a match yet: `fm_match` is linked into the test of the game's variables, which
also shows that no function and no variable is missing. A program links one of the two libraries, not both, because some
files are in each.

`fm_game` holds the game's ROM loader and heap, seven files of the decompilation's `src/main`:

| File | What it does |
| :-- | :-- |
| `func_80003AB0.c` | Reads the resource table from ROM and works out the size of every resource, once at boot. |
| `func_80003BD0.c` | Looks a resource up by its id (1 to 19458): where it is in ROM, its size, whether it is compressed. |
| `func_80003C94.c` | Loads a resource: reads it from ROM, and unpacks it if it is compressed. |
| `func_80003D64.c` | The unpacker (LZSS with a 4 KiB window). |
| `func_8000062C.c` | Reads ROM: by PI DMA on the N64; on PC through `port_rom_read`. |
| `func_800007D4.c`, `func_8000093C.c` | Allocate and free blocks of the game's heap: on PC through the port's heap. |

All of them except `func_80003D64.c` are a PC version under `TARGET_PC`, and `func_80003D64.c` has one PC line: it reads
the resource's size as a big-endian word.

The functions that turn a model part, an effect sprite and a picture into display lists, fifteen more files of
`src/main` and two of `src/ovl1`, which the asset viewer calls ([VIEWER.md](VIEWER.md)):

| File | What it does |
| :-- | :-- |
| `func_8000C398.c` | Loads a mesh into the game's 0x600-byte mesh buffer and builds a model part from it, with the four functions below. |
| `func_8000C314.c` | Takes one heap block for a part: its vertices, its material list and its triangle list. |
| `func_80010980.c`, `func_800109E8.c` | Take a part's vertices and commands from a pool instead, for a part that has one. |
| `func_8000C1A8.c` | Unpacks a mesh's vertices into the N64's 16-byte vertex records. |
| `func_8000BEB0.c` | Writes a part's triangle list: back faces culled, then two triangles per command. |
| `func_8000F278.c` | Writes a part's material list without a texture. |
| `func_8000CA18.c` | Gives a part its texture: loads it with `func_8000C8CC`, then writes the material list with `func_8000E784`. |
| `func_8000C8CC.c` | Loads a texture and its palette into blocks of the game's heap. |
| `func_8000C674.c` | Turns RGBA16 colours grey, for the game's grey mode (`D_80047EB0`). |
| `func_8000E784.c` | Writes a part's material list: the render state, and the commands that load the palette and the texels. |
| `func_8000F944.c` | Loads an effect sprite's texture and palette into a pair of buffers. |
| `func_80010800.c` | Turns a 16-entry palette into IA16, from one colour channel of each entry. |
| `func_8001072C.c` | Fills one vertex record. |
| `func_80023250.c` | Writes an effect sprite's material list. |
| `func_800DACD8_ovl1.c` | Draws a picture in tiles, one texture rectangle each. |
| `func_800E1448_ovl1.c` | Writes the commands that load one tile of a picture. |

On the PC a display-list command is 16 bytes, two pointer-sized words, the layout of LibUltraShip's `Gfx`, and a
command that holds an address holds the whole 64-bit pointer (`DL_ADDR` in the decompilation's `include/port.h`). The
game's records that hold such addresses grow with them; `port.h` gives their PC layouts (`ModelPart`, `ModelPool`,
`SpritePair`), and each game file that uses one checks its own view of the record against them. Palettes and texels
stay in the N64's byte order, as LibUltraShip reads them; vertices are in the PC's.

## How it is compiled

`fm_game_code()` in `CMakeLists.txt` gives every game file the same settings, so that GCC and Clang read code written
for KMC GCC 2.7.2 the way the N64 did, on a 64-bit PC: C17 with GNU extensions; `TARGET_PC`, which selects the PC
versions; `NON_MATCHING`, which selects the C versions of the routines the N64 build takes from hand-written assembly;
`-fwrapv`, `-fsigned-char`, `-fno-strict-aliasing` and `-ffp-contract=off`, which keep the N64's arithmetic and
memory rules; and errors for any code that would cut a 64-bit pointer down to 32 bits. Each setting has its reason
beside it in `CMakeLists.txt`.

The decompilation's `tools/port_check.py` compiles single files with the same settings before a PC change is
committed there; the two lists must stay the same.

`fm_game` is linked whole (`WHOLE_ARCHIVE`) into every program that uses it, and `fm_match` as object files. So when a
game file is added, the link names every function or variable it needs that the build does not have yet.

The build uses one compiler. `cmake --build --preset debug --target match_compile_check` has both GCC and Clang read
every file of the match with the build's settings, and fails on any error or warning (`tools/compile_check.py`).

## How the port and the game meet

| Side | File | What it holds |
| :-- | :-- | :-- |
| the game's | `include/port.h` (decompilation) | The PC's types (`RomAddr`, `ResDesc`), the ROM addresses, and the port functions the game calls. |
| the game's | `include/port_decls.h` (decompilation) | One PC declaration for each game function and variable that has PC code. |
| the port's | `src/game.h` | The same, for the port's own code, which cannot include the game's headers. |
| the check | `src/game_check.c` | Compiled with the game's settings and never linked: the build stops if the two sides ever declare something differently. |

The port provides the game with:

- `port_fatal` (`src/port.c`): prints a message and stops, where the N64 would hang or crash;
- `port_rom_read` (`src/rom.c`): copies bytes of the checked ROM; a read past its end stops the program;
- `port_res_loaded` (`src/port.c`): called once per loaded resource. It turns the numbers of five resources into the
  PC's byte order (`src/res_convert.c`, which says why all others stay as they are);
- `port_heap_alloc` and `port_heap_free` (`src/game_heap.c`): the game's heap. The N64's heap cannot run on a 64-bit PC
  as it is (that file says why);
- `port_ptr_to_slot` and `port_slot_to_ptr` (`src/slots.c`): the handles. Some of the game's records keep their N64
  layout on the PC, with 4 bytes for each address. Such a field holds a handle, a number that stands for a 64-bit
  address. The table gives each address one handle for the whole run, counted from 0x51000001, so that a number which
  is no handle stops the program instead of leading somewhere;
- `port_overlay_load` (`src/overlay.c`): what is left of loading an overlay (below);
- the functions of Nintendo's system library and of the sound library that the match calls (`src/game_sdk.c`):
  messages, threads, the controllers, the retraces, the graphics tasks and the songs. A program that runs the game
  gives `src/game_sdk.h` its hooks: one draws a display list, one waits for the next retrace, one fills in the
  controllers. Only one of the game's threads runs at a time, as on the N64, so two runs with the same input do the
  same.

## The game's variables

On the N64 the game's variables lie in the ROM's data, which is loaded with the code, and in memory that starts as
zeros. The game's C only declares them. The port defines them and fills them from your ROM, so neither this repository
nor the program holds a value of the game.

1. **The map.** The decompilation's `port/game_vars.tsv` has a row for each of them: its name, its N64 address, its
   size on both machines, and how each value in it is turned. The decompilation's `docs/port.md` says how it is made.
2. **The C.** When CMake configures, `tools/game_vars.py` turns the map into C in the build folder, `game_vars/`. Each
   object is one variable of its whole size, never a place inside a larger block: GCC and Clang take two names for two
   objects, and expect an array of 16 bytes or more to start at a multiple of 16.
3. **The values.** `game_data_init` (`src/game_data.c`), which `res_init` calls before any game code runs, has
   `src/game_vars_fill.c` fill the main program's variables. It turns each number from the ROM's byte order into the
   PC's, makes each N64 address a pointer (or a handle, or a function) and each display-list command the PC's 16 bytes.
   An address that leads to no variable stops the program with the variable's name.
4. **Overlay 4.** The N64 loads overlay 4, the match's code and data, from the ROM before every match. On the PC its
   code is part of the program. The game's loader `func_8000073C` calls `port_overlay_load`, which fills the overlay's
   variables again and clears those that start as zeros. They do not move, so pointers and handles to them stay valid.
   For overlay 1, the menus' code, the same function does nothing, and any other overlay stops the program.

Two variables of overlay 1, which the picture builders use, are not in the map: `src/game_data.c` defines them by hand.

A program that links only `fm_game` cannot fill overlay 4's variables, whose tables hold the addresses of functions
that it does not have. A program with `fm_match` hands those functions over first (`game_vars_use_functions`).

## The resources' byte order

Most resources are read byte by byte, or stay big-endian because LibUltraShip's renderer reads them so. Five hold
numbers that the game reads as plain C integers. `src/res_convert.c` lists every resource of the match by kind and turns
those five when `port_res_loaded` reports them. A resource that only the menus load is not sorted yet.

## Tests of the match's parts

None of them opens a window, and each planted mistake, a test of its own, must be reported:

| Test | Source | What it does |
| :-- | :-- | :-- |
| `slots` | `tests/slots` | The handles' rules, also from several threads. No ROM. |
| `game_vars_fill`, `game_vars_tool` | `tests/game_vars` | The filling and `tools/game_vars.py`, on a small map of the test's own. No ROM. |
| `game_vars`, `game_vars_reload` | `tests/game_vars` | All variables after the fill, compared by a separate reader in Python; then overlay 4 loaded again after every variable was overwritten. |
| `game_sdk` | `tests/game_sdk/main.c` | The system and sound functions by themselves. No ROM. |
| `game_sdk_frame` | `tests/game_sdk/frame.c` | The same under the game's own render thread, animation reader, songs and controllers. |
| `res_convert` | `tests/res_convert` | Every resource of the match, and the game's functions that read them beside the ROM's own instructions, which a small interpreter runs. |

`game_vars` compares the variables with the map, so it cannot tell whether the map is right.

## The ROM loader test

`rom_loader` (`tests/rom_loader/main.c`) loads all 19458 resources of your ROM with the game's loader and checks:

- one SHA-1 over every resource's descriptor and bytes, `RES_DIGEST`;
- that the game reported every load to the port;
- that the game's heap gives back every block it takes: 2 blocks in use while the tables exist, 0 after;
- the same digest from copies of the ROM in the `.v64` and `.n64` byte orders, made in memory;
- that a copy with one byte changed is refused.

`rom_loader_detects_change` runs it with one byte of resource 0x1EF changed after loading, and passes only when the
digest check fails. Both need the ROM; without it CTest lists them as skipped, and CI, which has no game code, does not
build them.

`RES_DIGEST` comes from `tools/res_digest.py`, a second reader of the resources, written in Python from the format,
which shares no code with the game's loader. Run it when the test's digest and the known one disagree, or after a
change to the loader:

```
python3 tools/res_digest.py ../source/baserom.z64 --manifest build/res_manifest.txt
FM_MANIFEST=build/res_manifest.txt ./build/debug/rom_loader
```

The first command prints the digest and whether it equals `RES_DIGEST`, and writes the manifest: one line per
resource, with its place in ROM, its size and a SHA-1 of its bytes. With `FM_MANIFEST` set, the test then names the
first resources that differ. The manifest lists hashes of game data, so it stays in the build folder, which git
ignores. `RES_DIGEST`, like the ROM's own SHA-1 in `src/rom.h`, is a fingerprint, not game data. Change it only to what
`res_digest.py` prints, never to what the test prints.

## Stepping through the game's code

A Debug build compiles the game's files without optimisation and with full debug information, so a debugger steps
through the decompilation's C as through the port's own.

```
./build/debug/final-mutiny --res 0x1EF
```

loads only resource 0x1EF (ids in decimal or in hex), and prints its size and first bytes. With a breakpoint in the
decompilation's `src/main/func_80003D64.c`, it stops in the game's unpacker. In VS Code, "Debug Final Mutiny: one
resource" asks for the id and does the same.

## Adding a game file

1. In the decompilation, on `port-groundwork`: give the file what it needs for the PC under `TARGET_PC`, and check it
   with `python3 tools/port_check.py FILE`, then with a full build (the decompilation's `docs/port.md`).
2. Here: a file of the match needs no step, as CMake takes the list from the decompilation. For `fm_game`, add the file
   in `CMakeLists.txt`. The link then names whatever the file needs that is still missing.
3. If a file uses a variable that the map does not have yet, write the map again in the decompilation
   (`python3 tools/port_data.py`).
4. Declare in `src/game.h` what the port calls or defines of it, and build: `src/game_check.c` compares it with the
   decompilation's declarations.
