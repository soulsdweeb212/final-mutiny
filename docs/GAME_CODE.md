# The game's code

Final Mutiny runs the game's own C code, compiled from the decompilation, not a rewrite of it. This page says where
that code comes from, how it is compiled, how the port and the game meet, and how the first game code, the ROM loader,
is tested and stepped through.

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
| `Game code: not built (... MSVC's options)` | Visual Studio's compiler, or clang-cl, which CMake also reports as MSVC. The game's settings are not written in their form yet. |

Without game code, `final-mutiny` only checks the ROM, and the tests that need game code are not built.

## What is compiled so far

The game's ROM loader and heap, seven files of the decompilation's `src/main` (the `fm_game` library):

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

## How it is compiled

`fm_game_code()` in `CMakeLists.txt` gives every game file the same settings, so that GCC and Clang read code written
for KMC GCC 2.7.2 the way the N64 did, on a 64-bit PC: C17 with GNU extensions; `TARGET_PC`, which selects the PC
versions; `NON_MATCHING`, which selects the C versions of the routines the N64 build takes from hand-written assembly;
`-fwrapv`, `-fsigned-char`, `-fno-strict-aliasing` and `-ffp-contract=off`, which keep the N64's arithmetic and
memory rules; and errors for any code that would cut a 64-bit pointer down to 32 bits. Each setting has its reason
beside it in `CMakeLists.txt`.

The decompilation's `tools/port_check.py` compiles single files with the same settings before a PC change is
committed there; the two lists must stay the same.

`fm_game` is linked whole (`WHOLE_ARCHIVE`) into every program that uses game code. So when a game file is added, the
link names every function or variable it needs that the build does not have yet.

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
- `port_res_loaded` (`src/port.c`): called once per loaded resource. Later steps turn resources into the PC's byte
  order there;
- `port_heap_alloc` and `port_heap_free` (`src/game_heap.c`): the game's heap. The N64's heap cannot run on a 64-bit PC
  as it is (that file says why).

`src/game_data.c` defines the game variables the loader uses, until a later step compiles the game's data itself.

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
2. Here: add the file to `fm_game` in `CMakeLists.txt`. The link then names whatever the file needs that is still
   missing.
3. Declare in `src/game.h` what the port calls or defines of it, and build: `src/game_check.c` compares it with the
   decompilation's declarations.
