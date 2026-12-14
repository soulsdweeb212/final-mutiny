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

Two libraries hold game files. `fm_game` has the few that the asset viewer runs. `fm_match`
(`cmake/match.cmake`) has all 1,280 that a match needs: those that a match reaches from its start, and all of overlay
4. CMake gets that list from the decompilation each time it configures, and configures again when a file that the list
depends on changes. `final-mutiny` links `fm_match` and plays matches with it, without the menus and for now without a
window ([below](#a-match-without-a-window)). A program links one of the two libraries, not both, because some files are
in each; where `fm_match` cannot be built, `final-mutiny` links `fm_game` and has no match.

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
  same. The random numbers that the N64's idle thread draws while the game waits are one for each frame here
  (`game_sdk_set_idle_random`).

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
   For overlay 1, the menus' code, the same function fills nothing, and any other overlay stops the program. A program
   can ask to be told of each load (`port_overlay_set_hook`).

Two variables of overlay 1, which the picture builders use, are not in the map: `src/game_data.c` defines them by hand.

A program that links only `fm_game` cannot fill overlay 4's variables, whose tables hold the addresses of functions
that it does not have. A program with `fm_match` hands those functions over first (`game_vars_use_functions`).

## The resources' byte order

Most resources are read byte by byte, or stay big-endian because LibUltraShip's renderer reads them so. Five hold
numbers that the game reads as plain C integers. `src/res_convert.c` lists every resource of the match by kind and turns
those five when `port_res_loaded` reports them. A resource that only the menus load is not sorted yet.

## A match without a window

```
./build/debug/final-mutiny --dev-match --headless
```

plays a whole match with the game's own code: The Rock against Steve Austin, both played by the computer, from the
first frame to the end that the game gives it. It skips the title and the menus, draws nothing and waits for no clock,
so a match of eight minutes takes a few seconds. `src/dev/dev_match.c` explains how a match starts and ends without the
menus. Without `--headless` the program says that there is no window for the match yet.

| Option | What it does |
| :-- | :-- |
| `--seed N` | Starts the game's random numbers at N: another number, another match. The same number gives the same match. |
| `--matches N` | Plays N matches in one run, each from where the random numbers of the last one ended. With a file, its first N; a file with fewer is a mistake. |
| `--match-file FILE` | Plays the matches of a text file (below), which can also be a pipe. |
| `--random-pads SEED` | Presses random buttons and moves the sticks of all four controllers, but never Start. It matters for men whom a controller plays, and it ends the decision sooner. |
| `--frame-cap N` | A match that is not over after N frames has failed (90,000 without this option; of 500 default matches the longest took 44,040 to its decision). |
| `--no-idle-randoms` | Leaves out the random number of each frame, for a comparison with the N64's code without its idle thread. |
| `--match-log FILE` | Writes one line for each frame (below). |
| `--res-log FILE` | Writes one line for each resource that the game loads ([below](#finding-a-fault-in-a-match)). |

The two logs replace an older log of the same kind, but no other file: the program then says that the file stays as it
is, and ends. So a forgotten file name cannot cost you your ROM.

The program checks each match and ends with exit code 1 if a check fails, with a line that starts with
`dev-match: FAIL` and says why:

- the match ends with a decision before its frame cap;
- it loads its first ten resources in the N64's order;
- it gives back every block of the game's heap, and the program holds no more memory than before;
- the game goes on. If it does nothing at all for 10 seconds, the program prints where each thread is and ends at once.
  If it reads the controllers, waits or loads 20,000 times without drawing a frame, the run ends too.

On a system that does not say how much memory a program holds (a C library other than glibc), the program prints that it
does not check that.

### The file of matches

One match a line: a name, then `KEY=VALUE` words in any order. A key that is left out has the value of the default
match. Numbers are decimal, or hex with `0x`; several values have commas between them, and one value alone counts for
all. Empty lines and lines that start with `#` are left out. `tests/dev_match/kinds.txt` has a match of each kind.

```
# a tag team match in arena 2; controller 1 plays the first man
tag flags=0x20CA rules=0x832 wrestlers=3,4,257,1 costumes=1,0,2,3 controllers=1,0,0,0 category=1 arena=2 home=2
```

The first group are the values that the game's menus leave for a match. `src/dev/match_setup.c` has their addresses,
their limits and the meaning of the flags. Before the first match starts, the program names a line whose match the game
could not play: too few men for its kind (two for a singles or cage match, three for a triple threat or handicap match,
four for a tag team match or one with a list, and one more for a guest referee), a list of entrants that does not fit
the men in the ring, or, in a triple threat or a match with a list, a controller that leaves too few numbers free above
it: there the game gives each place that nobody plays a controller number too.

| Key | Values |
| :-- | :-- |
| `flags`, `rules` | The kind of match with who is played by the computer, and the rules: bits, as the game has them. |
| `wrestlers`, `costumes`, `controllers` | Four each, one for each place in the ring, and -1 in all three for an empty place. A wrestler's id; a costume from 0 to 3; 0 for the computer or the controller from 1 to 4. |
| `levels` | Four: how well the computer plays, from 0 (Beginner) to 4 (Expert). |
| `entrants` | For matches with more men than four, all of them in their order: `ID:COSTUME:LEVEL`, with `;` between them, up to 101. The first four are the men in the ring, or with `teams` the first one of each team. |
| `health` | What every man starts with, from 1 to 255; 0 for the usual. |
| `arena`, `home` | The place: 0 to 9 a ring, 10 to 24 backstage; and the ring it belongs to. |
| `time-limit`, `count-out` | Each the number of a choice, 0 for none. |
| `seconds`, `teams`, `partner-time`, `category` | When the third and fourth man of a singles match come; the sizes of teams in the list; how long a partner may help; the kind of match once more. |
| `song`, `attitude-meter`, `replay`, `camera`, `music-volume`, `locked-items` | Options of the game. |
| `seed` | Where the random numbers start in this match. Without it they go on from the last match. |

The second group is for tests: `frame-cap` and `random-pads` as the options above, but for this match;
`random-start=1` also presses Start, which opens the pause menu; `leave-after=N` leaves the match after N frames as the
pause menu does, without a decision.

### Comparing two runs

`--match-log FILE` writes one line of text for each frame: the random numbers' seed, how far the match is, each man's
state, animation, health and place, and checksums of the game's variables and of the frame's drawing. Each line is in
the file before the next frame starts, so the log of a run that crashed ends with its last whole frame.
`src/dev/match_log.c` explains the columns and what the checksums leave out. Nothing in the log depends on the build or
the run, so the logs of a Debug, an asan and a Clang build of the same code are the same file.

```
./build/debug/final-mutiny --dev-match --headless --match-log build/a.log
./build/asan/final-mutiny --dev-match --headless --match-log build/b.log
python3 tools/match_log.py build/a.log build/b.log
```

The last command prints `the same`, or the first frame where the two differ with every column that does. The frame is
the place to stop in a debugger ([below](#finding-a-fault-in-a-match)). A log is made from the game's data, so it
belongs in the build folder.

A second match in the same run, from the same seed, goes exactly as the first (the columns of the seed, the men and the
match's variables). The main program's variables and the drawing differ a little, because some of them keep what the
last match left, as on the N64.

### Tests

All are in `tests/dev_match`. Those that play a match need the ROM; without it CTest lists them as skipped.

| Test | What it does |
| :-- | :-- |
| `dev_match` | The default match from its start to its natural end. |
| `dev_match_kinds` | A short match of each kind with random buttons: the tag team, cage, ladder and iron man matches, a Royal Rumble, a guest referee, backstage, and the pause menu. |
| `dev_match_restart` | A match that random buttons start again in the pause menu right after its decision is then a match without one. |
| `dev_match_log`, `dev_match_log_again`, `dev_match_repeatable` | Two runs of the same two matches write the same log. |
| `dev_match_second_match` | The second of two matches from the same seed goes as the first. |
| `dev_match_log_other_seed`, `dev_match_detects_seed`, `dev_match_detects_rest` | The comparison finds a match from another seed, and the variables that a second match starts with. |
| `dev_match_detects_...` | Each check above must see a mistake made for it: a low frame cap, a wrong file of matches, or `--fault NAME`, which makes one of the mistakes listed in `src/dev/dev_match.c`. |
| `dev_match_pipe` | A file of matches that comes through a pipe. |
| `dev_match_keeps_files`, `dev_match_no_name` | The options that write a file leave other files alone, also under a second name or a link, and need a name. |
| `dev_match_window` | Without `--headless` the program says that there is no window for the match yet. |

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

## Finding a fault in a match

Four tools help. None needs a window. The examples use the match without a window, `final-mutiny --dev-match --headless`.

**1. The crash report** (`src/crash_report.c`). When the program crashes, when `port_fatal` stops it, or when its
watchdog finds that the game hangs, it says on stderr what happened and where the game was:

```
Final Mutiny crashed: SIGSEGV, a read or write outside the program's memory, at address 0x10
Where: frame 1234, retrace 2468; resources loaded: 57, the last one 0x01EF
Functions, the innermost first:
  0  0x1a2b3c  func_80003D64
  1  0x1a1eff  func_80003C94
Their files and lines: addr2line -Cfpie /path/to/final-mutiny 0x1a2b3c 0x1a1eff
```

Copy the last line into a terminal to get the file and line of each function. For a hang there is one list for each
thread: the threads that only wait are in `turn_await`, and the other one is where the game hangs. On Windows the
report has no list of functions.

**2. The asan build** finds the reads and writes outside a variable that do not crash, and C that has no defined
result. It stops at the first one, names the file and line, and then prints the same "Where" line:

```
cmake --preset asan && cmake --build --preset asan
./build/asan/final-mutiny --dev-match --headless
```

It does not see every wrong read. GCC guards only the 32 to 63 bytes behind a variable, and Clang more behind a large
one; a read further away lands in another variable and is not reported.

**3. The resource log.** `--res-log FILE` writes one line for each resource the game loads, in order, such as
`frame 12: resource 0x01EF`. Frame 0 is everything before the first frame. Each line is in the file at once, so the log
of a run that crashed is whole. Two logs compared with `diff` show the first load that differs. Code that wants to see
each load as it happens uses `res_log_watch` (`src/res_log.h`).

**4. gdb.** A match with the same seed is the same match every time, so stop it where the frame of the report starts:

```
gdb -ex 'source tools/gdb/man.py' -ex 'break port_set_frame if frame == 1234' -ex run \
    --args ./build/debug/final-mutiny --dev-match --headless
```

`man` prints the four wrestlers, one line each, and `man 1` one of them. `man task->unk2C` prints the one that a
pointer or one of the game's handles leads to. `tools/gdb/man.py` says what each value in the line is and where that
comes from. The records are `D_80159990`; in a game file, `print D_80159990[1]` shows the line and every field that the
file declares (not in a Clang build, which leaves that type out of the debug information).

A Debug build also knows the game's macros: stopped in a game file, `print RES_COUNT` prints 19458, and
`info macro RES_COUNT` says where it comes from. The game's C has no names for its flags yet; such tests are plain
numbers.

In VS Code, the Run and Debug view has "Match: no window", the same with another seed, and the same with the asan build,
where the debugger stops at the fault itself. All three load `man.py`: type `-exec man` in the Debug Console. Build the
asan one once before, or let VS Code do it.

The tests of these tools are in `tests/debug_kit` and need no ROM: `res_log`, `crash_report_*` (each crashes on purpose,
in its own way, and the addresses in its report must lead to the right line), `planted_read` (the asan build: a game
function asked for a fifth wrestler must be reported with its file and line, and `planted_read_clean` must report
nothing) and `gdb_man` (a Debug build, where gdb is installed). Each has a control that must fail.

## Adding a game file

1. In the decompilation, on `port-groundwork`: give the file what it needs for the PC under `TARGET_PC`, and check it
   with `python3 tools/port_check.py FILE`, then with a full build (the decompilation's `docs/port.md`).
2. Here: a file of the match needs no step, as CMake takes the list from the decompilation. For `fm_game`, add the file
   in `CMakeLists.txt`. The link then names whatever the file needs that is still missing.
3. If a file uses a variable that the map does not have yet, write the map again in the decompilation
   (`python3 tools/port_data.py`).
4. Declare in `src/game.h` what the port calls or defines of it, and build: `src/game_check.c` compares it with the
   decompilation's declarations.
