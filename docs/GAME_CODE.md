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
| `Game code: compiled from ...` | The decompilation is there, on a branch with `include/port.h`, and the compiler is GCC or Clang (on Windows, clang-cl). |
| `Game code: not built (no decompilation in ...)` | No `include/common.h` in `FM_DECOMP_DIR`. This is the case in CI's jobs without the game's code. |
| `Game code: not built (... has no include/port.h ...)` | The decompilation is on a branch without the PC code, such as `main`: check out `port-groundwork`. |
| `Game code: not built (... has no port/game_vars.tsv ...)` | The branch is older than the map of the game's variables (below): update it. |
| `Game code: not built (no Python 3 ...)` | A small Python program writes the C of the game's variables. |
| `Game code: not built (... Visual Studio's own compiler, cl ...)` | The game's C needs GNU C and Clang's options, which cl does not take. The Windows presets use clang-cl, which does. |

Without game code, `final-mutiny` only checks the ROM, and the tests that need game code are not built.

With game code, the next lines are about the game files of the match program and of the whole game
(`cmake/game_files.cmake`):

| Configure prints | Why |
| :-- | :-- |
| `Match: compiled from 1280 game files` | The number of files that the decompilation's `tools/port_filelist.py` lists for the match. |
| `Boot: compiled from 2999 game files, ...` | The same for the whole game, `final-mutiny`. |
| `Game code: the set match's files are port/game_files_match.txt, not checked ...` (and the same for `boot`) | The tool cannot run, because the decompilation's `build.py` has never extracted the ROM's data (a clone without the ROM, as on CI and for a release): the build compiles the lists the decompilation keeps. |
| a warning, `Game code: .../port/game_files_match.txt is missing or out of date ...` | The tool ran, and its list differs from the kept one, which CI and the releases would compile. The build compiles the tool's list; write the kept one again as the warning says, and commit it in the decompilation. The tests `game_files_kept_match` and `game_files_kept_boot` fail until then. |
| a warning, `Game code: no list of the set match's files ...` | The tool could not list the files and the decompilation keeps no list; its message follows. Run the decompilation's `build.py` once. The programs that need the list are left out. |
| `Game code: final-mutiny is the player's program, with the whole game (2999 game files)` | `final-mutiny` is the whole game in a window. CI's job with the game's code and the releases check for this line. |

## What is compiled so far

Two libraries hold game files. `fm_game` has the few that the asset viewer runs. `fm_match` (`cmake/match.cmake`) has
all 1,280 that a match needs: those that a match reaches from its start, and all of overlay 4. CMake gets that list from
the decompilation each time it configures (or, without the ROM's data, takes the list the decompilation keeps), and
configures again when a file that the list depends on changes. `final-mutiny-match` links `fm_match` and plays matches
with it, without the menus, in a window or without one ([below](#a-match-in-a-window)). A program links one of the two
libraries, not both, because some files are in each; where `fm_match` cannot be built, `final-mutiny-match` links
`fm_game` and has no match. The game itself, `final-mutiny`, links the match's files and the rest of the game's
(`cmake/boot.cmake`, [below](#the-developer-boot)).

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

On Windows the compiler is clang-cl, Clang with Visual Studio's options, libraries, linker and debug information. It
takes Clang's own options when each has `/clang:` before it, which `fm_game_options()` adds, so the game's C gets the
same settings and is read the same way as on Linux. Two things differ: a Debug build's debug information is Visual
Studio's, which has no macros (`-g3` is left out there), and on 64-bit Windows a `long` is 32 bits where Linux's is 64.
The pointer checks above stop the build wherever a pointer would go through one; what else depends on it is the
decompilation's to say (its `docs/port.md`). The linker gives the functions their second names with `/ALTERNATENAME`
there, where GNU ld takes `--defsym`. The port's own C has Windows versions where it uses the system: the game's
threads (`src/game_sdk.c`), the handles' lock (`src/slots.c`), the developer match's watchdog
(`src/dev/dev_match.c`), the crash report (`src/crash_report.c`), the logs (`src/log_file.c`) and the step in which a
finished save file or archive takes the place of the old one (`src/file_replace.c`: `MoveFileEx` there, which, unlike
Windows' `rename`, replaces a file).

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
- `port_res_loaded` (`src/port.c`): called once per loaded resource. It turns the numbers of the resources that the
  game reads as plain C integers into the PC's byte order (`src/res_convert.c`, which says why all others stay as they
  are);
- `port_heap_alloc` and `port_heap_free` (`src/game_heap.c`): the game's heap. The N64's heap cannot run on a 64-bit PC
  as it is (that file says why). Each block is followed by 1,024 bytes of zeros, because the game's drawing reads past
  some blocks, where the N64 has the next block: a zoomed picture of the intro and the menus' wide texts are loaded with
  one row of texels too many, and a bar in the Smackdown Mall with 8 vertices of a block of 4. None of it shows. In the
  asan build only the drawing, and `--capture`, which writes down what the drawing loads, may read those bytes: any
  other access past a block is reported, as `use-after-poison`;
- `port_ptr_to_slot` and `port_slot_to_ptr` (`src/slots.c`): the handles. Some of the game's records keep their N64
  layout on the PC, with 4 bytes for each address. Such a field holds a handle, a number that stands for a 64-bit
  address. The table gives each address one handle for the whole run, counted from 0x51000001, so that a number which
  is no handle stops the program instead of leading somewhere;
- `port_overlay_load` (`src/overlay.c`): what is left of loading an overlay (below);
- the functions of Nintendo's system library and of the sound library that the match calls (`src/game_sdk.c`):
  messages, threads, the controllers, the retraces, the graphics tasks, and libmus's functions, which drive the port's
  music player (`src/audio/music.c`, [below](#the-sound)), one tick a retrace. A program that runs the game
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
   In the match program, for overlay 1, the menus' code, the same function fills nothing, and any other overlay stops
   the program (the developer boot's loads: item 5). A program can ask to be told of each load
   (`port_overlay_set_hook`).
5. **The whole game's map.** `final-mutiny` (below, "The developer boot") has its own map,
   `port/game_vars_boot.tsv`, written into the build folder's `boot_vars/`. It also has overlay 1 (the front end, in
   slot 1 at 0x800D9960) and overlays 2 (the logos, the intro and the title), 3 (the menus) and 5 (the Smackdown Mall
   and create-a-wrestler), one of them at a time in slot 2 at 0x80106760, which share N64 memory with overlay 4: the
   match fills both slots. On the PC each of their objects is still a variable of its own. `tools/game_vars.py` checks
   that no two objects overlap within one memory configuration (overlays 1 and 2, overlays 1 and 3, overlays 1 and 5,
   overlay 1 alone, overlay 4), and `src/overlay.c` remembers which overlay each slot holds (`port_loaded_overlay`), so
   that an N64 address is looked up among the overlays in memory now (`game_vars_set_in_memory`). One variable,
   D_801594D8, has a section of its own, `overlays.bss`: the main program reads it, and on the N64 it lies in the second
   slot's memory, which the loads of overlays 2, 3, 4 and 5 clear. Names with an overlay's mark (`D_80150640_ovl2`) are
   variables like the others; one in the section `other` (the port's own, such as overlay 3's `D_8016B920_ovl3`)
   counts only where its overlay is loaded.

Two variables of overlay 1, which the picture builders use, are not in the map: `src/game_data.c` defines them by hand.

A program that links only `fm_game` cannot fill overlay 4's variables, whose tables hold the addresses of functions
that it does not have. A program with `fm_match` hands those functions over first (`game_vars_use_functions`).

## The resources' byte order

Most resources are read byte by byte, or stay big-endian because LibUltraShip's renderer reads them so. Some hold
numbers that the game reads as plain C integers: five of the match's, and the developer boot's pictures, text sheets,
tables and frame bank. `src/res_convert.c` lists every resource of the match, of the developer boot, of the menus
(overlay 3) and of create-a-wrestler (overlay 5) by kind and turns those when `port_res_loaded` reports them; the menus'
backdrop tiles and create-a-wrestler's pictures stay big-endian, and create-a-wrestler's lists and tables stay as the
ROM has them, because overlay 5 reads them byte by byte.

## A match in a window

```
./build/debug/final-mutiny-match --dev-match
```

plays a whole match with the game's own code: The Rock, whom you play on controller 1 (the keyboard or the first game
pad, [below](#playing-with-a-game-pad-or-the-keyboard)), against Steve Austin, whom the computer plays, from the first
frame to the end that the game gives it (`--players 0`: the computer plays both). It skips the title and the menus;
`src/dev/dev_match.c` explains how a match starts and ends without them. There is no sound yet.

**The picture.** The game hands each frame over as several lists of drawing commands, one for each *graphics task*
(about five). The port chains them into one (`src/frame_chain.cpp`), and Fast3D, LibUltraShip's renderer, draws that as
one picture. The game's lists are drawn as they are; `src/dev/match_window.cpp` says why they can be chained.

**The speed.** The N64 starts a new TV picture, a *retrace*, 60 times a second, and the game takes two of them for each
frame. The window lets the retraces come by the computer's clock (`src/dev/retrace_clock.c`), so the game runs at the
N64's speed on a display of any refresh rate. A frame that comes late by less than a tenth of a second is made up for.
After a longer stop, such as a window that is held, the game goes on at its normal speed and does not run fast to catch
up.

**In the window.** F1 shows and hides the menu bar (`src/debug.cpp`, Turnbuckle Dive's). Its Settings menu opens the
Input Editor (below) and the graphics settings ([below](#graphics-settings)); its Debug menu the Match Inspector
([below](#the-match-inspector)), the Player Console ([below](#the-player-console)), the Sound Test
([below](#the-sound-test)), LibUltraShip's Console, Stats and Gfx Debugger, as in the asset viewer
([VIEWER.md](VIEWER.md)), and the log level ([below](#the-players-launch)). Its
Enhancements menu, for what the port adds to the game, has the Boot setting ([below](#the-splash-screen)), Hide the HUD
([below](#draw-groups)) and the Sound Player ([below](#the-sound-player)) in the game's program, `final-mutiny`; the
developer match has nothing there, so it shows no Enhancements menu. At the right end, Reset starts the game again
([below](#reset)) and Quit ends the program, as does closing the window or Ctrl+C in the terminal. The program then ends with exit code 0 if no check has failed. The
window's settings (`final-mutiny.cfg.json`) and LibUltraShip's log (`logs/final-mutiny.log`) lie beside the program; in
the player's launch that log is the console log ([below](#the-players-launch)).

**F1 and the game pads.** Only the keyboard's F1 opens the menu bar; no game pad button does. LibUltraShip's
controller navigation, with which a pad's View (Back, or Select) button would open it, stays off, as in Turnbuckle
Dive: the port has no menu item for it and sets no value for it, and View plays the N64's Z in the default layout
([below](#playing-with-a-game-pad-or-the-keyboard)). The test `graphics_settings` checks that no file of `src` turns it
on. A Steam Deck in Game Mode has no keyboard: give a spare button, such as a back grip, the keyboard's F1 in Steam's
controller layout for the game. LibUltraShip itself still reads `gControlNav` from the settings file, so a file in
which someone wrote `"gControlNav": 1` by hand, or typed `set gControlNav 1` in LibUltraShip's Console (which saves
it), would turn the navigation on, as it would in Turnbuckle Dive; deleting that line, or `set gControlNav 0`, turns it
off again.

### Graphics settings

F1, Settings, Graphics changes what the window does with the game's picture (`src/graphics_settings.cpp`, adapted
from Turnbuckle Dive's). LibUltraShip does the work and keeps each value in `final-mutiny.cfg.json`; the game itself
never sees them, so it plays the same with any of them. Left alone, each setting keeps its starting value, the first
one listed in its row, and the window draws as it did before the menu had them.

| Setting | Name in the settings file | Choices | Takes effect |
| :-- | :-- | :-- | :-- |
| Fullscreen (F11) | `Window.Fullscreen.Enabled` | off, on | at once |
| Borderless fullscreen | `gSdlWindowedFullscreen` | off, on. Shown only where the renderer has the choice (OpenGL): DirectX 11's fullscreen is always borderless. | the next time fullscreen is turned on |
| VSync | `gVsyncWanted` | on, off. Greyed out where the renderer cannot turn it off. | at once |
| Frame rate | `gFrameRate` | 30 (the game's), 60 ([below](#60-pictures-a-second)) | at once |
| Internal resolution | `gInternalResolution` | 100 %; from 50 % to 200 % of the picture's size in the window, in steps of 25 % | at once |
| Anti-aliasing (MSAA) | `gMSAAValue` | off, 2, 4 or 8 samples a pixel. A graphics card that cannot do that many does as many as it can. | at once |
| Texture filter | `gTextureFilter` | three-point (the N64's), linear, none | from the next start |
| Renderer | `Window.Backend.Id` | OpenGL, DirectX 11. Shown only where there are two, on Windows. | from the next start |

More details:

- The game draws a 480x240 picture. The window always shows it at the shape 4:3 (`ShowGamePicture` in
  `src/context.cpp`).
- **VSync** is the port's own setting, not LibUltraShip's `gVsyncEnabled`, which the window works out from it at each
  60th picture and when the menu shows it (`ChooseVsync` in `src/dev/match_window.cpp`): VSync is on when the player
  wants it, the screen refreshes at least 40 times a second, and the run is not a test's full-speed run. On a slower
  screen a picture that waits for the refresh would take time from the game, which draws 30 a second; the menu then
  says that VSync stays off. The game keeps its speed either way (the retraces come by the computer's clock).
- On Windows the window draws with OpenGL unless the settings file names DirectX 11. Where OpenGL cannot draw, the
  window uses DirectX 11 for that run, and the settings file goes back to OpenGL for the next start.
- Before the window starts, `CheckGraphicsSettings` corrects values that someone edited by hand. Each becomes the
  nearest choice the menu offers. Anti-aliasing rounds down to 8, 4, 2 or off. An unknown texture filter becomes
  three-point. The resolution is kept between 50 % and 200 %.
- **The tests' runs** (`--full-speed`, and `--capture`, which saves pictures) start with the starting values of the
  settings the window reads when it starts (resolution, anti-aliasing, texture filter, borderless fullscreen, VSync),
  whatever the settings file holds, and leave the file as it was (`StartGraphics::Defaults` in `src/context.h`). So a
  player's or a developer's choices never reach a test's pictures, though the tests share the build folder's settings
  file. They also draw one picture for each frame, as at the frame rate 30, unless the test asks for 60 with the
  hidden option `--frame-rate 60`.
- The test `graphics_settings` checks the corrections and the tests' starting values with a settings file of its own,
  and that no file of `src` turns on the controller navigation (above); `graphics_settings_window` and
  `graphics_settings_window_test-run` start the window with such a file and check what Fast3D draws with, and that
  LibUltraShip reads the navigation as off.

### 60 pictures a second

The game makes 30 frames a second: its render thread waits for two retraces before each frame (`func_80003138`), on
every screen, and on the PC every frame takes exactly two. Everything in the game is timed by those frames, so the
port goes on making 30. With F1, Settings, Graphics, Frame rate at 60, the window draws each frame twice: first a
picture with every 3D thing halfway between where the frame before drew it and where this frame draws it, then the
frame as the game made it (`src/frame_scene.c` and `src/frame_blend.cpp`, adapted from Turnbuckle Dive's). The game
never sees any of it: only the drawing changes, so the game plays exactly the same at 30 and at 60.

- **What moves.** The game places each 3D thing with one matrix of its work block (`WorkBlock.mtx`, loaded with
  `gSPForceMatrix` by `func_800028B4`), the thing's place in the world times the camera (`D_80062BA8`). At the frame's
  last graphics task the game still stands still, and `frame_scene_read` reads the camera and, for every chain of the
  scene list (`D_80060BA0`, `D_800619B2` entries, also the blocks left out of this picture because they are outside
  it), each block's two matrices (one for each of the game's two frame buffers: the render thread chooses one in a
  local variable, so both are kept) and its node's place in the world and parents. Hidden nodes (`unk18 & 0x80`) and
  flat ones (`unk19`), which `func_800022D8` leaves out too, are left as they are. So are the HUD, the menus' flat
  pictures and the fades, which the game places straight in the picture, and everything that is not a matrix:
  colours, textures and vertices show the frame's own.
- **How it moves.** `FrameBlender` keeps the frame before and blends it with the frame now. A thing that hangs from
  another (a wrestler's parts on the body) is blended on its parent, a thing on its own in the world; its place goes
  straight from one to the other, its turn the shorter way round, its size in between; then the camera, blended too.
  Fast3D draws the frame's list with those matrices in place of the list's own (`Interpreter::Run`'s second argument,
  which LibUltraShip's patch 0003 also honours for `gSPForceMatrix`).
- **What is not blended**, and so drawn as the frame has it, with what hangs from it: a thing that was not there in
  the frame before, one that jumped further than 120 units or turned by more than 90 degrees, and a body that takes
  another pose at once (a fifth of its parts jumped or turned by more than 60 degrees). A mesh whose triangles join
  parts is blended whole or not at all. Nothing is blended when the camera cut to another view, when another overlay
  loaded in between (a node's address may then hold another node), after a frame that came more than two retraces
  after the one before (the game waited without drawing, as while it loads), and after the splash's unseen frames. The
  halfway picture is then the frame's own, drawn twice.
- **No Mercy's limits** were measured with a scratch build that logged every frame's scene (about 130,000 frames:
  the boot along nine routes through the intro, the menus, the Mall and create-a-wrestler into matches of six kinds
  with their entrances, random buttons in the menus, and developer matches of every kind). The camera that follows the
  action eases towards its place: after the action jumps it turns by up to 16.3 degrees and moves by up to 165 units in
  one frame, a little less in each frame after. The intro cuts between shots by as little as 8.7 degrees without a
  move, 2.9 degrees with a move of 100, or 11.1 degrees with 16, each after a frame in which the camera hardly moved. So
  no single limit tells the two apart, as Turnbuckle Dive's 13 degrees and 118 units do for Revenge (they would blend
  those cuts of the intro). A camera change is a cut when it turned by more than 20 degrees or moved further than
  200 units, or when it is more than twice the change of the frame before plus 2 degrees or 20 units: then the camera
  did not get there by moving. On the logs this finds every change that stands out from the frames on both sides of
  it, and leaves about one frame in 500 of the following camera unblended (the first frame of a sudden ease). A cut
  made while the camera already moves fast, by less than twice its change of the frame before, would be blended: the
  logs cannot tell it from the camera's own movement. Things move by up to 110 units a frame; most moves of 80 to 100,
  and nearly all above, come in a single frame between two in which the thing stands, so the limit is 120 (Revenge's:
  190). The turn and pose limits are Turnbuckle Dive's; the halfway pictures of strikes, holds, throws and fast camera
  swings that were looked at show nothing squashed or out of place, and at the cuts the halfway picture is the frame's
  own. Every matrix the frames' lists load for a 3D thing was found equal to the thing's place times the camera, from
  the bank the list uses.
- **When 60 is drawn.** Only on a screen that shows at least 59 pictures a second (or one whose rate is not known);
  on a slower one the menu says that the game stays at 30. A frame whose last retrace came more than half a retrace
  behind the retraces' clock is drawn once, so that the game catches up: the two pictures take a 60th of a second of
  the game's 30th, and a few frames of heavy work in a row (the menus' loads) would otherwise leave it further behind
  each time, until the clock started again. A computer that cannot draw 60 rests at 30: after 15 frames in a row that
  kept the game waiting longer than 40 ms (from the halfway picture's start to the end of the frame's own, against the
  33.3 ms of one of the game's frames), for 10 seconds, then each time for twice as long, up to 5 minutes
  (`FrameRate`).
- **What it costs.** Twice the drawing. And the frame's own picture shows a 60th of a second later than at 30:
  both pictures must be drawn while the game stands still at the frame's last task (once it goes on, it changes the
  vertices and lists the frame points at), and LibUltraShip's pacing holds the own picture until a 60th of a second
  after the halfway one. At 30 the window shows a frame as soon as it comes. (Turnbuckle Dive, which holds every
  picture until its slot, shows it no later at 60; Final Mutiny's pacing is the retraces' clock, so this differs.)
  The game's speed is unchanged: the retraces still come by the computer's clock, and the retrace after the frame is
  then already due. Measured over 1,000 frames of a match in the window at the N64's speed (debug build): from the
  frame's last task to its own picture shown, 2.9 ms at 30 and 20.0 ms at 60 (17.0 ms later); 60.00 retraces a second
  and the clock never started again, both ways; the same match log. The halfway picture shows at once (its pacing is
  lifted for it), so the frame's own comes a 60th of a second after it, not later.
- **What draws one picture.** The Gfx Debugger's hold and the Match Inspector's pause draw the frame's own picture
  again and again, and its slow motion draws only the own one; pictures that are saved (`--capture`) are the own
  ones. The tests' runs at full speed or saving pictures draw once unless a test asks for 60 (`--frame-rate 60`,
  hidden, for `--dev-boot` and `--dev-match` in a window).
- At the end of a window run, `dev-match: window: N pictures halfway between frames, M of them blended; ... K frames
  drawn once, behind the clock` says how many halfway pictures were drawn, how many moved something, and how many
  frames came too late for one.
- Tests: `frame_blend` checks the blending on frames of its own (no ROM); `dev_match_window_sixty` plays the two
  matches at 60 and `..._sixty_same_match` finds the same match log as without a window;
  `dev_match_window_sixty_setting` takes 60 from a settings file of its own at the N64's speed, at 60 retraces a second
  as at 30; `dev_boot_route_sixty` runs route 1 at 60, and the route check finds the original's overlays, seeds and
  resources.

### The Match Inspector

F1, Debug, Match Inspector shows the match as data: the four men in a table, the match's own values and a map of the
ring from above. It can also pause the game, run it a frame at a time and slow it down, and hide parts of the picture
([below](#draw-groups)) (`src/dev/match_inspector.cpp`, adapted from Turnbuckle Dive's). It is in both programs that
show the game, `final-mutiny-match --dev-match` and the player's `final-mutiny`, where the table fills whenever a match is played: the attract demo, an exhibition, a
championship. Elsewhere it says that there is no match, and its pause and step still work.

| Key | What it does |
| :-- | :-- |
| F5 | Shows or hides the inspector. |
| F6 | Pauses or resumes the game. "PAUSED" shows at the top left while it is paused. |
| F7 | Runs one frame, then pauses. |
| F8 | Changes the slow motion: each retrace takes 1, 2, 4 or 8 times as long, then back to 1. |

The keys are the keyboard's only, and work with the inspector hidden too. No game pad button opens or drives it: on a
Steam Deck, open it from F1 ([above](#a-match-in-a-window)) and use its buttons. The same three actions are buttons at
the top of the inspector, with the slow motion beside them (`x1`, `x2`...), and commands of LibUltraShip's Console (F1,
Debug, Console): `pause`, `step` or `step 10` (that many frames, then pause), and `slowmo 4` (1 to 16; 1 is the normal
speed). Whether the inspector shows is saved in the settings file (`gMatchInspectorShown`); the pause and the slow
motion are not, so each start is at the normal speed.

**What it shows.** The top line has the game's frame since the program started, the match's frame (`D_80144CAC`), its
phase (`D_801591FC`: 0 and 1 the start, 2 the match, 3 the decision, 4 decided) and the seed of the random numbers
(`D_80053780`). The next has how many men the match has (`D_80158F10`), the match's flags (`D_80097EC0`: 0x1000
singles, 0x20C0 a tag team match, 0x4000 one man after another...), the ring or backstage area (`D_80159628`) and the
game's pause menu, when it is open (`D_80151EDC`, `D_80151EDE`). The table has a column for each of the four men,
from their records `D_80159990` (`src/dev/man_record.h` lays the record out; `tools/gdb/man.py` shows the same in
gdb, except that its place is the body's, +0x120); an empty place stays blank:

| Row | What it shows | Offset |
| :-- | :-- | :-- |
| wrestler | the game's short name for him ([below](#the-names-of-the-men)) and, in brackets, his id in hexadecimal | +0xA0 |
| costume | 0 to 3, or ? while it is not known: for a man who runs in, until the game has loaded him, and in some kinds of match for good | `D_8015961C` |
| plays | the computer or a player; a referee, a manager or run-in, the other team | +0xE9 |
| state, step | the state in hexadecimal, with a name for the few that are identified (`src/dev/man_states.h`), and the step in it | +0x14, +0x18 |
| animation, frames left | the animation's id in hexadecimal and its frame; the frames it has left | +0xA6, +0xA4, +0xA2 |
| x y z | where he stands; y is 90 on the mat, and the ring's corners are at x and z of 230 and -230 | +0xFC |
| angle | the way he faces, from 0 to 0xFFF (the game counts a full turn as 0x1000), and in degrees | +0x10C |
| place | in the ring or on the apron; other values in hexadecimal | +0x82 |
| health | health over its upper limit, both 255 at the start | +0xAA, +0xAC |
| spirit | the meter, or SPECIAL and its amount while that is on | +0xAE, +0xB0, +0xEE |
| body | five values that start at 50 and fall with hits; which part is which is not known | +0x2C4 |
| opponent, distance, partner | the opponent's number and the distance to him; the partner's number (his own in singles) | +0x08, +0x2B8, +0x0C |
| held by, 2nd attacker | marked "(inferred)": the record's first two numbers, taken to be these from Turnbuckle Dive's game, where they come in the same order. A grapple in a match will prove or disprove it. | +0x00, +0x04 |

The map shows x to the right and z up, from -460 to 460, with the ring's inside (-230 to 230) lighter. Each man is a
dot in the colour of his column, with a line where he faces. Which way angle 0 faces is not established: the line
takes Turnbuckle Dive's, 0 towards z and 0x400 towards x (inferred). Backstage the map still shows the ring.

**How it works.** The window draws in the hook of the frame's last graphics task, on the game's thread, while the
game's own threads stand still (`src/game_sdk.h`). So the records do not change while the inspector reads them, and it
only reads: a match with the inspector showing writes the same log as without it. The window's code is built without
the game's (CI builds it alone), so it reads the game through a function that the programs give it
(`man_records_read` in `src/dev/man_records.c`, `MatchWindowOptions.read_men`). Outside overlay 4 the records still hold
the last match's values, so the reader then gives nothing but the frame.

- **The pause** keeps the game in that hook: the window draws the same frame again and again, as the Gfx Debugger
  does when it holds a frame (and the Gfx Debugger still works while it is paused). The game's memory, which the frame's
  drawing commands point into, stays as it is, no retrace comes and the pads are not read, so the game and its sound
  stand still, and the pads do not rumble. After the pause the retraces' clock starts again from that moment, as after
  any long stop ([above](#a-match-in-a-window)), so the game does not race to catch up. A step lets the asked number of
  frames run, then holds the next one.
- **The slow motion** makes each retrace take that many times as long (`RetraceClock.slow` in
  `src/dev/retrace_clock.h`). The game still counts one retrace at a time, so it plays exactly as at the normal speed,
  only slower. Its sound is muted meanwhile (`fm::MuteSoundOutput` in `src/audio/sound_output.h`): the synthesizer and
  the music go on as before, but make too little sound a second to play without breaks. At full speed (the tests'
  `--full-speed`) there is no clock to slow.

### Draw groups

Everything that a match draws is a *node* of its scene, and each node has a draw group (`SceneNode.unk18`), which
decides when it is drawn. Under the ring map the Match Inspector has a box for each group that a match uses. A group
without its tick is left out of the picture, and the match plays on as before.

| Group | What it holds |
| :-- | :-- |
| 0 | The arena: the crowd with its signs, the stage, the floor, the barricades; the steel steps on the far side; the parts of a man who is outside the ring on its far side |
| 6 | The ring mat (`func_8001B548`) |
| 3 | The ring posts, the turnbuckles and their cables, and the steel cage of a cage match (`func_8001B548`), and the sprites of the hits (`func_80023E9C`, inferred) |
| 4 | The men in the ring, with their shadows, the ropes (`func_80022B98`), and steel steps on the near side |
| 1, 2 | The parts of a man who stands on the apron or climbs over the ropes, with their shadows: 1 on the far side, 2 on the near side |
| 5 | The HUD, the pause menu and the fades; the lens flares of the arena's lights; the parts of a man who is outside the ring on its near side |

This is what the pictures show with each group hidden, and with each one alone. The groups of a man's parts come from the
code: `func_800151A0` chooses one for each part at every frame, by where it is, and whether a side of the ring is the far
or the near one comes from `func_800231A4` (0 or 5, in `D_80084620`). So one box does not always hide a whole man, and
without group 5 a man outside the ring can lose parts too. Backstage the men are always in group 4, and the room and its
furniture are split between groups 0 and 4. Group 7 is not used.

The game draws without a depth buffer: what is drawn later covers what was drawn before. Each frame it sorts the
scene's chains of work blocks by their depth (`func_80002400`) and then picks them in eight passes (`func_80002730`):
group 0's lists, group 0's meshes, group 6, group 3, group 4's meshes, group 4's lists, group 5's meshes, group 5's
lists. The meshes of groups 1, 2, 3 and 6 go with group 4's (the table `D_80043618`), and lists of groups 1, 2 and 7
would never be drawn; a box counts by the node's own group. "Draw order (depth sort)", under the boxes, lists the
chains in the order of that sort:

| Column | What it shows |
| :-- | :-- |
| # | the chain's place in the order |
| group | its node's draw group |
| kind | `mesh` or `list` (a display list); `2D` when it is placed straight in the picture, without perspective |
| depth | what the game sorts by |
| z | its centre's distance in front of the camera |
| drawn | `yes`; `hidden`, when the game itself does not draw it; `switched off`, when a box or "Hide the HUD" hides it |

A chain that is listed with `yes` can still be out of the camera's view: the game leaves such a mesh out as it picks.

**The HUD.** "HUD only" hides the meters, the portraits, the names, the timer and the big messages: the flat nodes of
group 5, but not the pause menu (`D_80151F00`), which would go on taking the buttons unseen, nor the fades to black and
white (`D_80158F18`). "Hide the HUD" in F1's Enhancements menu does the same in the player's `final-mutiny`, and is saved
(`gHideHud`). The boxes of the inspector are not: each start shows everything. So that a player's choice never reaches
a test's pictures, the runs at full speed and those that save pictures do not read `gHideHud`. Outside a match nothing
is hidden.

On the command line `final-mutiny-match --dev-match` takes `--hide-group N`, once for each group to hide, and
`--hide-hud`. A box, the setting and `--hide-hud` each hide the HUD on their own; the inspector says so when one of the
other two does.

**How it works** (`src/draw_switches.c`, adapted from Turnbuckle Dive's `src/dev/dev_records.c`). The game leaves out a
node whose group has the bit 0x80. The render thread (`func_80003138`) picks what a frame draws in one call, of
`func_80002730`, and the decompilation has a call of `port_scene_choose_begin` just before it and one of
`port_scene_choose_end` just after, on the PC only. The first sets the bit in the nodes that are switched off, and the
second gives each of them its own byte back. No other thread of the game runs in between, and what `func_80002730`
writes only the render thread reads, so the game never sees the bit: the match log and the men's log are those of a
match without a switch, but for the columns `main` and `draw`, which have what is drawn in them. With no switch on,
nothing of the game is read or written. A change takes effect with the next frame, so press F7 to see it while the game
is paused.

With everything hidden the game would send no graphics task at all. The port draws a picture when one comes, so F1's
menu would stand still and nothing could be switched on again. `port_scene_choose_end` then puts one empty work block in
the frame, whose task only clears the picture.

### The Player Console

F1, Debug, Player Console shows each of the four men, live, and keeps a log of what happens to them
(`src/dev/player_console.cpp`, adapted from Turnbuckle Dive's). It is in the same programs as the Match Inspector. It is
opened with the mouse or the keyboard; no game pad button opens it. The first time, it opens whole, its close box too,
in a game window of 640x480. Only whether it shows is saved (`gPlayerConsoleShown`).

The table has a row for each man: his name, his wrestler id in hexadecimal, his costume, where he is (the ring, the
apron, or the record's number for a place that has no name yet), x y z, his animation with its frame and its length
(+0x2EC), and his state, as in the Match Inspector. Memory, below it, lists where these lie: the N64's address of each
man's record (`D_80159990` + 0x358 for each man) and the one it has in the PC's memory, for a debugger, and the N64's
addresses of his id (+0xA0 in the record) and his costume (`D_8015961C` + 2 for each man).

The log has a line for each of these, with the match's frame, the man and where he stood:

| Line | What happened |
| :-- | :-- |
| `anim 0x2E70 <- 0x2E6F  blend 0` | The game started an animation on him with its own function, `func_8012F848`: the new one and the one it replaces. The blend is the function's third argument, which the game keeps in `D_801593D8`: how the new animation is blended in (inferred). |
| `anim 0x2E70 restart  blend 0` | The game started the animation that he has already from its start, as it does at each round of one that loops. It clears his animation first (`func_8012F83C`), so the port is told of none; where it then starts another one, the line has the one he had. |
| `anim 0x2E70 <- 0x2E6F  set directly` | At the frame's end he has another animation, and the game did not start it with that function. |
| `... from another record` | The function was called with his number for a record that is not his. None has been seen. |
| `now on the apron (was in the ring)` | He went into or out of the ring or onto or off the apron (the bits 1 and 2 of +0x82; the other bits have no name yet and give no line). |

It listens from the program's start, shown or not, so the log has what came before the window was opened; it keeps the
last 5,000 lines. While a match loads, the game runs each man through some 37 animations, and the empty places too; the
log has the men's at match frame 0 and leaves out those of a place without a man. The boxes above the log choose which
lines show: by kind, and by man. Clear empties the log, Copy takes the lines that show, and Save writes them to
`player_console.txt`, beside the settings file. Follow keeps the newest line in view while the log stands at its end.

**How it works.** The game says itself when it starts an animation: the decompilation's `func_8012F848` has a call of
`port_anim_started` in it, on the PC only, at the point where its table `D_801593A0` still holds the animation that is
replaced. `src/game_sdk.c` passes the call to `man_events` in `src/dev/man_records.c`, which only notes it (at most
1,024 between two pictures; the log says how many were lost beyond that). At the frame's last graphics task, while the
game stands still, `man_events` looks at the four records for what nobody told it of, and the window takes the events
and makes the lines. So the Player Console only reads: a match with it showing writes the same log as without it.
Without a window nothing listens.

The console (F1, Debug, Console) also takes `player_log PATH`, for the tests: every line from then on goes to that file
too, behind the number of the game's frame. `dev_match_window_player_log` holds that file against the men's records at
each frame's end ([below](#tests)).

### The names of the men

The Match Inspector and the Player Console show a wrestler by the game's short name, or by the long one if he has no
short one. `roster_wrestler` (`src/dev/roster.c`) looks for him where the game does: in the costume table that the menus
keep (`D_80047E90`, which has every wrestler as the save has him), then, in a match, when that table is gone, among the
match's entrants (`D_80097FE0`, copied from the table before the match), and for one of the game's own wrestlers in the
ROM at last. So a wrestler who was renamed in the game's editor, a built-in one too, has his new name here. The Sound
Player shows the short names too, but always the ROM's ([below](#the-sound-player)).

A name belongs to a wrestler in a costume, as some of the game's wrestlers are another person in another costume. While
the costume is not known, the name is the first costume's.

### Reset

F1's Reset, Ctrl+R (which LibUltraShip sends to its console as `reset`) and the console's `reset` start the game again
from its boot, in every window of the game: the player's launch, the developer boot and the developer match
(`src/restart.h`; adapted from Turnbuckle Dive's). It is the console's power switch, not its reset button: the whole
program starts again, with the same command line, because the game's main loop never returns and its variables have
changed since the ROM filled them. Reset closes the window as Quit does, so the save, the settings and the logs are
written first, and `main` then starts the program again as the last thing it does.

- **Linux:** the new start takes the process's place (`execv`), so the terminal and Steam still see the same game.
- **Windows** has no such call: the first process closes its window, starts the second with its own command line, waits
  for it and passes its exit code on. So each Reset leaves one more waiting process until the game ends. A debugger
  stays on the first process, which only waits: in Visual Studio, Debug, Attach to Process attaches it to the new one.
- The new start prints `reset: started again by Reset (N so far)`, which its console log has too. The log of the start
  before is `logs/final-mutiny-previous.log`, as after any start. It shows the splash screen or the original's logos as
  the Boot setting says.
- A start that a Reset made runs no `--window-command` or `--window-commands` (the tests' options), so that a `reset`
  among them cannot repeat for ever.

The test `restart` (`tests/restart`, no ROM, on Linux and Windows) checks the command line, the count and the exit code
across two Resets; its controls are `restart_no-restart` (a Reset that starts nothing) and, on Windows,
`restart_unquoted` (Turnbuckle Dive's `_execv`, which takes an argument with a space apart). `dev_boot_reset_same`
(`tests/dev_boot/reset.py`, Linux) resets the boot at frame 650 and checks that the 700 frames after it have the seeds,
the error log and the save file of a plain start with the same save; `dev_boot_reset_match` resets the developer match.
The control of each (`--fault reset-no-restart`) must fail.

### The Sound Player

F1, Enhancements, Sound Player lists every song, sound effect and menu sound of the game, each with a Play button, and
plays them with the game's own sound functions, so that they go through the game's sound code and the port's music
player ([below](#the-sound)) as the game's screens and matches play them (`src/dev/sound_player.cpp` and
`src/dev/sound_player_game.c`, adapted from Turnbuckle Dive's). It is in the player's `final-mutiny` (and
`final-mutiny --dev-boot` in a window), not in `final-mutiny-match`: two of the game's functions it calls are in the
whole game's files only. It is opened with the mouse or the keyboard; no game pad button opens it. Only whether it shows
is saved (`gSoundPlayerShown`).

- **Songs**: the 71 song numbers of 1 to 79 that the song table (`D_800480D8`) fills, by number. The table makes each a
  *song* (one of the 27 song resources, 0x2C0 to 0x2DA), a *layered part* (the menus' two four-part songs, 14 to 17 and
  18 to 21, which crossfade from part to part) or a *jingle* (an effect of the jingles' bank). The other 8 numbers are
  none. The window shows what each is, its volume (`D_80048180`; songs 1 to 6 follow the options' setting) and where the
  game asks for it, as far as the code and the data show: the menus' songs (`func_8010F3FC_ovl3`), the matches', and
  the entrance songs with the wrestlers who enter to them (below). None of it has been heard on those screens in a run
  yet.
- **Unused jingles**: the 7 jingles of the bank that the table leaves out, each at the song number that its place gives
  it, in brackets (jingle 1 at 24, then 29, 33, 45, 51, 53 and 68). Only the song requester starts a jingle, and it
  takes the number from the table, so the game never plays these. No built-in wrestler has their entrance numbers and
  create-a-wrestler does not offer them, so nothing in the game names them either. Play fades the game's song out and
  then starts the jingle with the game's own `func_800037EC`, as the requester does.
- **Sound effects**: the 181 effects 0 to 0xB4 that the game plays, in the order their streams are stored in the ROM,
  with their category (a menu sound, a match sound through `D_80048238`, or other) and their priority. They play at the
  volume set above the list, in the middle, as the match starts its effects (`func_8000367C`).
- **Menu sounds**: the menus' 44 sound ids, 0x401 to 0x42C, each with the effect it plays (`func_800173C0`).
- At the top: what plays, Stop the song, Stop the effects (the jingles too), the fade between two songs (16 frames at
  first), and the game's own music and effects volumes (`func_80003944`, `func_80003A38`; 127 from the boot), which
  hold until the game sets them again.

The Console (F1, Debug, Console) also takes `play_song N`, `play_jingle N` (0 to 49, the jingles' bank) and `stop_song`.
The window writes a line when a song starts, with its handles, and when the songs go back to the game.

**The names.** They are the game's own, in its capitals, read from the ROM or the archive while the program runs
(`src/dev/roster.c`); none of them is in this repository. An entrance song is song 22 plus the wrestler's entrance
number (`func_8000AAF4`), 0 to 57:

- Create-a-wrestler lists 49 of these songs by name, in resource 0x4A53: for each an entrance number and a text
  (`func_8011B760_ovl5`). That is the window's Name; the other songs have none, and show their kind there.
- A row of `D_80047124` has a record for each of a wrestler's four costumes, with his entrance number at +0x4 and, at
  +0x10, the number of his texts in resource 2: his name, a short name and a title (`func_8000B834`, `func_8000B780`).
  Where it plays lists the 64 built-in wrestlers so, by the short name of each costume, as some rows are another person
  in another costume. Songs 36 and 76 are none of theirs: a wrestler gets them only in the game's editor. The editor can
  also give a built-in wrestler another name and another song, which the save keeps; the list shows them as the ROM has
  them.
- Song 65 has an entrance's number too, but no wrestler has it and the list does not offer it. Overlay 2 asks for it on
  four screens around a match (`func_8010B5BC_ovl2`).

The reader takes its own copy of the two resources (`res_copy` in `src/resources.c`), without the game's loader and
heap, so the resource log and the game stay as they are, and it reads only when the window is drawn, while the game
stands still. It also finds created and renamed wrestlers, in the menus' costume table or among a match's entrants, for
the developer windows that show a match's men ([above](#the-names-of-the-men)); the Sound Player lists only the built-in
ones, as the ROM has them, the same on every screen. The
test `roster` (`tests/roster`) checks it against checksums of the names, which a separate reader gave, and that reading
changes nothing of the game's.

**How the Sound Player borrows the songs.** The game's screens ask for their song at every frame through
`func_80017C64`, the song requester. It fades out what plays, waits 15 frames once that is quiet, then loads the new
song into its one buffer and starts it; for a layered song it starts all four parts and crossfades to the part asked
for over 16 calls. Play asks for the song the same way, once each game frame until it plays (at most 600 frames). A
screen's next request would take it away at once, so while the player has a song the screens' own requests wait:
`func_80017C64` tells the port the song first (`port_song_asked`, a `TARGET_PC` change in the decompilation), and
returns at once while the Sound Player holds the songs. The game's other song calls are held back in `src/game_sdk.c`:
its `MusStop` leaves the songs alone, its `MusStartSong` gives 0, and its `MusHandleStop` leaves a held song. Turnbuckle
Dive holds only those libmus calls and lets the requests run. That does not work in No Mercy: its requester keeps more
state of its own (the loaded layer bank, the crossfade, the 15-frame wait), which the screens' requests would change
under the player's song; a menu that asks for the other layered song would make the player's start again at every
frame. The songs go back to the game (a request for no song, which fades the player's out) when the player stops the
song, when it ends, when it did not start, or when the game goes on to another screen: another overlay, another screen
of the menus (`D_800457A4`) or around a match (`D_800A872C`), or a screen that asks for another song. The screen then
starts its own song again, even when it is the same one. Unless the Sound Player plays a song nothing is held:
`port_song_asked` only notes the song, and the requester goes on as on the N64.

The window acts once a game frame (`port_frame`): the Gfx Debugger and the Match Inspector's pause draw the same frame
again and again, and the requester counts its waits in its own calls. Its play and stop buttons ask the music player
whether a sound still plays without going through the game, so the `--sound-log` holds no questions the game never
asked. While the player starts a song, the requester runs twice a frame (a screen's held request still counts down
before it returns), so its 15-frame wait (`D_80048508`) and the crowd sounds' limiter (`D_800484E8`) count down twice as
fast: the player's song starts about 8 frames after the old one is quiet, not 15. A held jingle is an effect, which the
game's own `MusStop` of the effects (between screens around a match) ends; the songs then go back to the game.

The test `sound_player_window` (`tests/sound_player/check.py`, Linux only) plays songs in a window run of the boot
through the console (`--window-commands`, for the tests only: commands of the window's console, each run after the
frame it names) and checks them in the `--sound-log`. On the title, a layered song, a jingle and a song each start; the
game starts nothing of its own while they play; at the intro's screen the songs go back to the game, whose next song
then starts at the same frame as without the Sound Player; and after a stop the screen's own song starts again. Its
control lets the game's requests go on, as Turnbuckle Dive's hold does (`--fault song-hold`), and must fail.
`sound_player_window_names` plays an unused jingle with the window shown, and `sound_player_window_shown` runs the boot
into the attract demo's match twice, with the window hidden and shown: the sound, seed and resource logs and the
hand-over file are the same. Its control, `sound_player_window_detects_change`, plays a song and must fail. The test
`game_sdk` checks the hold itself.

### The Sound Test

F1, Debug, Sound Test plays one raw sample of a sound bank straight on the port's synthesizer
([below](#the-sound)), without the game's code: a check by ear that each sample sounds right (`src/dev/sound_test.cpp`
and `src/audio/sound_test_voice.c`, adapted from Turnbuckle Dive's). It is in every window of the game, and only whether
it shows is saved (`gSoundTestShown`).

1. Pick the **Bank** (Songs, Sound effects or Jingles) and the **Sample**. The window then sets the note that plays the
   sample as it was recorded, 48 for most, and says how long it is, whether it loops and its tuning.
2. Set the **Note**, **Volume**, **Pan** (0 left, 64 middle, 127 right) and **Reverb** (how much goes to the game's
   reverb), each 0 to 127.
3. Press **Play**, and **Stop** to end it. Changes are heard at once while the sample plays.

The Console also takes `sound_test BANK SAMPLE [NOTE VOLUME PAN REVERB]` (banks 0, 1 and 2; the recorded note, 100, 64
and 0 when left out) and `sound_test_stop`. Each Play and Stop writes a line.

The sample plays on the synthesizer's last voice, 23, which the music player hands out last; when the game needs it
too, one cuts the other off. The synthesizer makes its sound at the game's retraces, so nothing is heard while the
Match Inspector or the Gfx Debugger holds the game, nor in slow motion. Turnbuckle Dive's window gives the voice all its
values at every picture. Here only a changed one is sent, and none while fewer than 128 of the synthesizer's 256 updates
are free: the game's music needs them too, and while the game is held none comes back. The last change then follows when
the game goes on.

The Sound Test makes sound by design, so no test runs it on a real sound device. `sound_test_voice`
(`tests/sound/test_voice.c`) renders the voice into memory: every sample of the three banks starts at its recorded
pitch, the sound is what the synthesizer makes of the same values, an unchanged window sends nothing, and a held game's
music keeps its updates. Its controls send every value at every picture, and leave the sample's tuning out. `sound_test_window` (`tests/sound_test/check.py`,
Linux only) plays a sample in a window run of the boot with SDL's dummy sound driver: the game's own sound calls stay
the same, and the `--sound-wav` file differs from that of a run without the sample only while it plays. Its control
plays it at volume 0. All the controls must fail.

### Playing with a game pad or the keyboard

In the window the game reads LibUltraShip's controllers: the keyboard and any game pad that SDL knows. These are the
defaults; F1, Settings, Input Editor changes them, and the settings file keeps the changes.

| N64 | Keyboard | Game pad (an Xbox pad's names) |
| :-- | :-- | :-- |
| Stick | arrow keys | right stick |
| D-pad | W A S D (up, left, down, right) | left stick and d-pad |
| A, B | H, Y | A, X |
| C up, left, down, right | U, G, J, K | Y, LB, B, RB |
| L, R, Z | T, I, Z | LT, RT, View |
| Start | space bar | Menu |

- **Controllers.** Each game pad plays a controller of its own, in the order the pads were plugged in: the first
  controller 1, which the keyboard also plays, the second controller 2, and so on. A pad keeps its controller while it
  stays plugged in, and one plugged in later takes the lowest free one; a fifth pad plays controller 1 too
  (`src/pad_ports.h`). When nothing else plays (no pad file, pad script, pad bot or random buttons), the game is
  told which controllers are plugged in: controller 1 always, and each one with a pad. The program says when the
  game's count changes ("the game counts controllers 1 as plugged in from frame 5").
- **Game pads.** SDL knows the common pads (Xbox, PlayStation, Switch). For others it reads `gamecontrollerdb.txt`,
  SDL_GameControllerDB's list of pads (zlib licence, `gamecontrollerdb.LICENSE.txt`), which the build puts beside the
  program; a newer copy can be dropped in its place. Without a pad, the keyboard plays.
- **Rumble.** A pad that can rumble gives its controller a Rumble Pak, so the game finds one there and starts and stops
  its motor, as on the N64 (`src/game_sdk.c`). The rumble stops while the Gfx Debugger holds a frame, when the pad is
  taken out, and when the program ends. The Input Editor sets how strongly each controller's pad rumbles. Without a
  window, and in a window where something else plays, the game is told that no controller has a Rumble Pak.
- **Settings.** `final-mutiny.cfg.json` beside the program keeps the mappings. A settings file from a build before
  these defaults has other mappings: LibUltraShip's own, or an earlier keyboard layout of the port's (I J K L the C
  buttons, U L, O R). The program replaces those once with the defaults above, and keeps the changes made after that.
- While a window of the F1 menu takes the keyboard (as when typing in the Console), the game sees nothing pressed.

At the end the program prints how many retraces a second the game got, and how long the game's work and the drawing took
for each picture. Some options are for the window or for single frames; the table [below](#a-match-without-a-window)
has the others, which work with and without a window.

| Option | What it does |
| :-- | :-- |
| `--full-speed` | Does not wait for the retraces or the display. |
| `--stop-after N` | Ends the run after N frames of the first match, without a failure. |
| `--capture FOLDER --capture-frames LIST` | Saves single frames of the first match into a folder that is there already. The list has numbers from 1 and ranges, such as `30,300-302`. For frame 30 it writes the picture, `port_00030.png`, without the menu bar, and the display lists as text, `dl_00030.txt` (`src/dev/frame_capture.c` explains the format). With `--headless` it writes only the text. |

The pictures and lists are made from your ROM, so keep the folder in the build folder and never add them to a commit.

A build without LibUltraShip (`-DFM_BUILD_HELLO=OFF`) has no window; the match then needs `--headless`.

## A match without a window

```
./build/debug/final-mutiny-match --dev-match --headless
```

plays the same match, frame by frame, but draws nothing and waits for no clock, so a match of eight minutes takes a few
seconds. It also keeps to one processor core, which makes the game's threads change places faster; in a window the
program may use all cores.

| Option | What it does |
| :-- | :-- |
| `--seed N` | Starts the game's random numbers at N: another number, another match. The same number gives the same match. |
| `--matches N` | Plays N matches in one run. Without a file each is the default match again, from the seed the first one started with and with the same pads, so that it plays as the first ([below](#two-matches-from-one-seed)). With a file, its first N, each from where the random numbers of the last one ended unless its line gives a seed; a file with fewer is a mistake. |
| `--players N` | Places 1 to N are played on controllers 1 to N, the others by the computer; 0 to 4, and each of those places must have a man. The default is 1 in a window and 0 without one, or 1 with `--pad-bot`. Only the players' controllers can pause the match; with no player, every controller can. |
| `--pad-script FILE` | Presses buttons as a text file says ([below](#pad-files-and-pad-scripts)). |
| `--pad-bot SEED` | The pad bot plays the players' controllers: it holds the stick in one direction for a while and now and then presses A, B, L, R, Z or a C button, never Start and never two at once. The same seed gives the same presses. |
| `--record-pads FILE` | Writes every read of the controllers to a pad file, as the game got it. Like the logs, it replaces only an older pad file. |
| `--replay-pads FILE` | Gives the game the reads of a pad file instead, and nothing else: the same options then give the same match, `--players` included ([below](#pad-files-and-pad-scripts)). |
| `--match-file FILE` | Plays the matches of a text file (below), which can also be a pipe. |
| `--random-pads SEED` | Presses random buttons and moves the sticks of all four controllers, but never Start. It matters for men whom a controller plays, and it ends the decision sooner. |
| `--frame-cap N` | A match that is not over after N frames has failed (90,000 without this option; of 500 default matches the longest took 44,040 to its decision). |
| `--no-idle-randoms` | Leaves out the random number of each frame, for a comparison with the N64's code without its idle thread. |
| `--match-log FILE` | Writes one line for each frame (below). |
| `--men-log FILE` | Writes the whole records of the four men at each frame, for a comparison with the original game ([below](#comparing-with-the-original-game)). A whole match takes some 70 MB. |
| `--res-log FILE` | Writes one line for each resource that the game loads ([below](#finding-a-fault-in-a-match)). |
| `--hide-group N`, `--hide-hud` | Leave a draw group, or the HUD, out of the picture ([above](#draw-groups)): in a window, or in captured frames. |

Only one of `--pad-script`, `--pad-bot` and `--replay-pads` at a time.

The three logs replace an older log of the same kind, but no other file: the program then says that the file stays as it
is, and ends. So a forgotten file name cannot cost you your ROM.

The program checks each match and ends with exit code 1 if a check fails, with a line that starts with
`dev-match: FAIL` and says why:

- the match ends with a decision before its frame cap;
- it loads its first ten resources in the N64's order;
- it gives back every block of the game's heap, and, without a window, the program holds no more memory than before;
- the game goes on. If it does nothing at all for 10 seconds, the program prints where each thread is and ends at once.
  If it reads the controllers, waits or loads 20,000 times without drawing a frame, the run ends too.

The time in the window's own code does not count for the 10 seconds: the player may hold the window, or the Gfx Debugger
a frame, for as long as they like.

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
./build/debug/final-mutiny-match --dev-match --headless --match-log build/a.log
./build/asan/final-mutiny-match --dev-match --headless --match-log build/b.log
python3 tools/match_log.py build/a.log build/b.log
```

The last command prints `the same`, or the first frame where the two differ with every column that does. The frame is
the place to stop in a debugger ([below](#finding-a-fault-in-a-match)). A log is made from the game's data, so it
belongs in the build folder.

### Two matches from one seed

A second match in the same run, from the same seed, goes exactly as the first (the columns of the seed, the men and the
match's variables). The main program's variables and the drawing differ a little, because some of them keep what the
last match left, as on the N64. Before each match the program writes everything the menus would leave again, the
health that the last match wrote back included, and with `--matches N` the first match's seed; the pad script and
the pad bot start again from their beginning, and a pad file of one match is replayed again for each. What still
differs, in the main program's variables, at every frame of the default match:

- the counters that go on from one match to the next: which of the two frame buffers and their display lists is next
  (`D_80043610`, with `D_80062B68` and `D_80062B88`), which controller is looked at for a Rumble Pak in this read
  (`D_80043660`), and a frame counter (`D_80047EBC`);
- the sounds of the crowd that keep playing, with their handles and which of three is next (`D_800484E4` to
  `D_800484F4`, `D_80076280`, `D_80076558`), and a fade (`D_80089036`). The sound functions number their handles on
  from the last match (on the N64 in `D_8008D2A0`, here in `src/game_sdk.c`), so the crowd's handle differs even when
  everything else is put back;
- what was left in work buffers (`D_8006A270`, `D_80071DA0`, `D_800845F0`);
- the last match's result, which only its decision writes (`D_8009FDEC`, `D_800A10E0`, `D_800A8458`, `D_800A84F0`).

The drawing differs too, because of three things that the first match leaves behind. All three are the game's own
code at work, so the N64 does the same:

- The tint colours (`D_80062B68`, `D_80062B88`) have a table for each of the two display-list buffers, but the game
  only ever sets the table of the buffer that is current (func_80001918), as when the game starts and when a match
  starts. So in the first match the second table stays zero, and every mesh drawn into that buffer gets primitive and
  environment colour 0; from the second match on both tables hold the same colours. This changes every frame.
- Which buffer is current when a match starts (`D_80043610`) decides which table that match's start sets.
- The game's 900 work blocks, its records of the meshes that it draws (at `D_80060B90`, in its heap), are cleared
  once, when the game starts. At a match's first frame three of the arena's meshes (in `D_800785B0`) get another sort
  key from what the last match left in their work blocks, and are drawn in another of the frame's graphics tasks; from
  the second frame on their keys are the same as in the first match.

A third match therefore draws as the second does. Put back before the second match as they were before the first,
these three make its drawing the same as the first one's at every frame; with all of the main program's variables and
the sound handles' count put back too, its whole log is the same. `pads_second_match` compares the other columns, and
its control shows that these two do differ.

### Pad files and pad scripts

One *read* is one time that the game reads its controllers, all four at once. In a match that is once for each frame,
before the frame is made, and three more times after the match's last frame. The *frame* of a read is the number of
frames that the match had drawn when it came: 0 for the first read, and the read of frame F is the one that frame F + 1
of the match log is made with. `src/dev/dev_pads.h` has the details.

A **pad file**, which `--record-pads` writes, is `FMPADS01` and then 24 bytes for each read: the frame, which
controllers are plugged in, and each controller's buttons and stick. A replay checks each read's frame against the
game's, so a file recorded with other options fails ("the pad file is out of step"), at the latest where the match
becomes longer or shorter than the recorded one, instead of quietly playing another match. A file that ends while the
game still reads fails too. A recording of several matches (a file of matches, or `--matches N`) replays each match
with its own reads, and a pad file of one match is replayed again for each match. `tests/pads/make_pads.py` writes a
pad file of plain inputs whose reads fit any frame.

A **pad script** is a text file with one press a line; `#` starts a comment:

```
# FRAME INPUTS [FRAMES [PAD]]: pause at frame 600, close the menu 100 frames later
600 START
700 START
# hold the stick of controller 2 to the right for 30 frames, with B
900 X=80+B 30 2
```

The inputs are A, B, Z, START, L, R, DUP, DDOWN, DLEFT, DRIGHT, CUP, CDOWN, CLEFT, CRIGHT, `X=N` and `Y=N` for the stick
(-80 to 80 on a real controller), or NONE, joined with `+`. A press lasts FRAMES frames, 1 if left out, on controller
PAD, 1 if left out. A controller that the script names is the script's for the whole match. `tests/pads` has scripts
that open and close the pause menu and that start the match again from it.

**Who fills the pads.** For each read, in this order: a replayed pad file gives all four controllers and nothing else
changes them; otherwise random buttons (`--random-pads`), or in a window the window's controllers; then the pad script
takes the controllers it names, or the pad bot those of the players; then the program's own presses: A after the
decision, so that the match ends, and Start when `leave-after` has to close a paused match; and last the read is
recorded. While a pad file is replayed or recorded, or a script or the bot plays, the game is told that all four
controllers are plugged in and that none has a Rumble Pak, as without a window, so that a recording made in a window
replays the same without one, with the same players. The pad file does not keep them: a window has one player unless
`--players` says otherwise, and a run without a window has none, so a recording made in a window is replayed without
one with `--players 1` (without it, the replay plays another match and fails out of step by its end).

The program prints when a player pauses the match, when the pause menu closes, when the menu starts the match again,
and at each match's first frame who plays each man, as the game has it.

### Comparing with the original game

The measuring stick is the original game. It runs in the emulator Project64, which is only a tool on the developer's
computer and never a part of the port. A script inside Project64, `nm_lockstep.js`, plays the same match there and
writes down what the game does; the port writes the same from its own run; and `tools/n64_compare.py` compares the two.
The script is in neither repository: it lies with the decompilation's local notes. What both sides write is made from
your ROM, so keep it out of the repository too.

| What | From Project64 | From the port |
| :-- | :-- | :-- |
| The four men, the seed of the random numbers, how far the match is and the decision, at every frame | `nm_men.bin` | the file of `--men-log` (`src/dev/men_log.c` describes it) |
| The display lists of chosen frames, with every vertex and matrix | `dl_NNNNN.txt` | the same (`src/dev/frame_capture.c` describes it) |
| The pictures of these frames | `fb_NNNNN.png`, 480x240 | `port_NNNNN.png`, as the window shows it |

NNNNN is the number of the frame in its match, from 1, on both sides.

**The script's match.** The script starts the match as `src/dev/dev_match.c` does: straight from the boot, without the
title and the menus, with the settings of `src/dev/match_setup.c` in the same variables. It understands a line of a
[file of matches](#the-file-of-matches), also its `random-pads` and `leave-after`, and presses the same buttons. Two
things must be the same on both sides:

- The N64 draws random numbers without end while it waits, as many as there is time for. The script takes that out of
  the game, and the port runs with `--no-idle-randoms`.
- The N64 draws a frame in one thread while another already makes the next frame. That one then changes what is still
  being drawn: the brightness of a vertex, a colour that fades, a mesh that goes away. The port draws the whole frame
  first (`src/game_sdk.c`). So the script makes the second thread wait for the first. The men and the seed are the
  same with and without this; the display lists are the same only with it.

**The steps.**

1. Project64 (a 4.0 development build) needs its debugger and the interpreter core turned on, and "Randomize SI/PI
   interrupts" turned off. For pictures, set `frameBufferEmulation\copyToRDRAM=1` in the settings file of its graphics
   plugin GLideN64, so that each picture comes back into the N64's memory whole. Keep copies of the two settings files,
   and put them back afterwards.
2. Put `nm_lockstep.js` into Project64's `Scripts` folder, and add `Autorun Scripts=nm_lockstep.js` under `[Debugger]`
   in `Config/Project64.cfg`.
3. Say in the file `config.json`, in the script's output folder, what to record. This plays the default match and
   captures three frames:

   ```json
   {"capture": [1, 100, 300]}
   ```

   `"seed": N` starts it from another seed, and `"match": "LINE"` plays a line of a file of matches. The script
   explains the other keys.
4. Start Project64 with the ROM. When `done.txt` is there, the match is over; close Project64. The default match of
   20,925 frames takes about a quarter of an hour.
5. Let the port play the same match twice, once for the men and once in the window for the frames:

   ```
   mkdir -p build/frames
   ./build/debug/final-mutiny-match --dev-match --headless --no-idle-randoms --men-log build/port.men
   ./build/debug/final-mutiny-match --dev-match --no-idle-randoms --stop-after 301 --capture build/frames \
       --capture-frames 1,100,300
   ```

   With `--headless`, `--capture` writes the display lists alone.
6. Compare, with the script's output folder as `N64`:

   ```
   python3 tools/n64_compare.py records N64/nm_men.bin build/port.men
   python3 tools/n64_compare.py frames N64 build/frames
   ```

**The results.** `records` prints `the same` with the number of frames, or the first frame that differs, with the place
in the record, the name where it is known, and both values of everything that differs there. It compares every byte of
the four records. Of an address it compares which variable it leads to; for the game's heap, whose blocks lie elsewhere
on the PC, only that it leads into the heap.

`frames` compares the display lists line by line, without the addresses, and names the first lines that differ. One
value is only counted: the flag of a vertex, which the game does not set in the ropes and nothing reads. Then it cuts
the port's picture to the game's 4:3, averages it down to 480x240 and looks at how far each pixel is off: 95% of them
must be within 32 of 255 in red, green and blue. Most of the others are the edges of things, which the port draws in the
window's finer resolution.

GLideN64 draws at the size of its own window. Only when that is a whole multiple of the N64's 480 columns does its copy
lie exactly where it should: with the usual window of 640x480, everything lies up to a quarter of an N64 pixel too far
to the left and to the top, more and more towards the right and the bottom. So a picture that is full of fine edges,
such as the mesh of a steel cage, can end a little below 95% although nothing in it is wrong. Look at the difference
then (`--out`), or run Project64 once more with `video\windowedWidth=960` and `video\windowedHeight=720` in GLideN64's
settings file: there the same pictures lie in the same place. The dots on even areas are GLideN64's as well, which
dithers its copy; the game turns the N64's dithering off. One kind of difference is real: the N64 draws some parts, such
as the ropes, with a microcode (F3DLX.Rej) that leaves out every triangle that reaches far beyond the picture's edge,
where the port draws the part that is in the picture. A rope close to the camera then has a gap on the N64 and none in
the port. `--out DIR` writes both pictures at the same size and one of their differences, and `--no-pictures` leaves the
pictures out.

Both end with exit code 0 when everything agrees, 1 for a difference, 2 for a file that cannot be used and 77 when a
file is missing. The test `n64_compare` (`tests/n64_compare`) checks the tool itself on small files of its own: each
mistake planted in them must be named.

### Tests

All are in `tests/dev_match`, and those named `pads_` in `tests/pads`. Those that play a match need the ROM; without it
CTest lists them as skipped.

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
| `dev_match_draw_base`, `dev_match_hide_group_0` to `..._6`, `dev_match_hide_hud`, `dev_match_hide_all`, `dev_match_detects_wrong_group`, `..._kept_hidden`, `..._no_empty_picture` | Two matches without a draw switch, and the same two with each draw group, the HUD and everything hidden (`tests/dev_match/draw_switches.py`). Each frame must draw nothing of what is hidden and all else as often as without the switch (the tests' `--draw-log FILE`, `src/dev/draw_log.c`), the men's log must be the same byte for byte, and the match log in the columns of the game. Another group hidden than the one asked for, nodes that stay hidden in the game, and a frame with everything hidden that sends no graphics task must be reported. |
| `dev_match_draw_base-paused`, `dev_match_hide_hud_paused` | The same for the HUD in a match whose player opens the pause menu: the menu stays. |
| `pads_bot`, `pads_replay`, `pads_replay_same`, `pads_detects_other_options` | One player, played by the pad bot to a pinfall or a submission, with every read recorded; the replay gives the same log. Replayed with other players, the file is out of step. |
| `pads_replay_plain`, `..._again`, `..._changed`, `pads_plain_same`, `pads_detects_changed_byte`, `pads_detects_end` | A pad file of plain inputs replayed twice gives the same log; with one byte of read 1001 changed, the log differs first at frame 1001. A file that ends too soon fails. |
| `pads_two_matches`, `pads_second_match`, `pads_detects_second_match_rest` | Two default matches from one seed; the second goes as the first, but for the variables listed above. |
| `pads_one_player`, `pads_no_player`, `pads_detects_player` | The same match with one player and with none, nothing pressed: the men differ from the first frame on. |
| `pads_pause`, `pads_restart`, `pads_detects_no_pause`, `pads_detects_no_restart`, `pads_other_pad`, `pads_detects_other_pad` | Pad scripts open and close the pause menu and start the match again from it; without Start, or without the A that confirms, they do not. With one player, Start on controller 2 does not pause; with two it does. |
| `pads_area`, `pads_area_not_restart` | A bot match walks backstage and back; the program says that the men moved to another area, and does not call it a restart, although the game sets the match up again for the new area. |
| `pads_players`, `pads_players_none`, `pads_detects_...` | Who plays each man, as the game has it, with and without `--players`; wrong commands and scripts. |
| `dev_match_window_log`, `..._same_match`, `..._detects_seed` | A match in the window writes the same log as without one. A log from another seed differs. |
| `dev_match_window_kinds` | A short match of each kind in the window. |
| `dev_match_window_plugged`, `..._detects_plugged` | With one player the window tells the game which controllers are plugged in: the keyboard's controller 1, not all four. Without a player the game keeps all four. |
| `dev_match_window_speed`, `..._detects_full_speed` | Ten seconds of a match at 60 retraces a second, within 1%. With `--full-speed` the check must fail. Linux only, and not in the asan build, which is too slow for it. |
| `dev_match_window_slow_motion`, `..._detects_normal_speed` | The Match Inspector's slow motion 2 gives 30 retraces a second, within 1%; at 1 the check must fail. Linux only, as the speed check it shares, and not in the asan build. |
| `dev_match_window_inspector`, `..._inspector_same_match`, `..._detects_hidden_inspector` | With a settings file of its own (in `$SHIP_HOME`) that shows the Match Inspector, it shows in every picture and reads the match in each, and the two matches write the same log as without a window. A settings file that does not show it must fail the check. Linux only, where LibUltraShip reads `$SHIP_HOME`. |
| `dev_match_window_player_console`, `..._player_console_same_match`, `..._detects_hidden_player_console` | The same for the Player Console, which also opens whole, its close box too, in a game window of 640x480. Linux only, for the same reason. |
| `dev_match_window_player_log`, `..._detects_unheard_animations`, `..._detects_missing_start`, `..._detects_late_hook` | The Player Console's log of two matches, held against the men's records at each frame's end (`--men-log`, `tests/dev_match/player_log.py`): every new animation of a man has its start in the log, the last one that the log has in a frame is the one in his record, each start names the animation that he had before it, and no start came from another record. A run in which the window hears of no start (`--fault anim-hook`), the log without one of the starts, and the log read as if the game told of a start only after it had noted the new animation, must fail. Linux only. |
| `dev_match_window_sixty`, `..._sixty_same_match`, `..._detects_thirty` | At 60 pictures a second (`--frame-rate 60`), a picture halfway between every two frames, nine in ten of them blended, and the two matches write the same log as without a window. At 30 the check must fail. On Windows too, where LibUltraShip draws with DirectX 11. |
| `dev_match_window_sixty_setting`, `..._detects_setting_30` | F1's Frame rate at 60, from a settings file of its own (in `$SHIP_HOME`), at the N64's speed for ten seconds: the halfway pictures, 60 retraces a second within 1%, as at 30, and the clock never started again. The setting at 30 must fail the check. Linux only, and not in the asan build. |
| `dev_match_window_pause`, `..._detects_no_pause` | The Match Inspector's `step 100` lets the match run 100 frames, then holds it while the program goes on; asked to end then, it ends with exit code 0. Without the pause the check must fail. Linux only: the check asks the program to end by a signal (SIGTERM), and on Windows Python's `send_signal` ends it at once (TerminateProcess). |
| `dev_match_window_hold`, `..._detects_hang` | A window held for 12 seconds does not set off the check for a hang. A game that stands still for as long does. |
| `dev_match_window_close`, `..._detects_no_close` | Closing the window ends the program with exit code 0. A program without a window must fail the check. Linux only (a signal closes it). |
| `dev_match_window_all_cores`, `..._detects_one_core`, `..._headless_one_core` | Every thread may use every core in a window, and not without one. Linux only. |
| `dev_match_window_capture`, `..._detects_white`, `..._detects_no_frame`, `..._detects_list` | Captured frames: the same lists with and without a window, and pictures that show something. The first frame, which is white, must fail. So must a frame that never comes, and a wrong list. |
| `dev_match_window_draw_switches`, `..._detects_no_hiding` | Frame 300 in the window with each draw group, the HUD and everything hidden: each changes the picture, and a group, but for 1%, only where it paints itself: where it changes the picture of the groups that the game draws before it. Without a switch the lists are the same as without a window. With switches that hide nothing the check must fail. |
| `dev_match_window_hud_setting`, `..._detects_hud_shown`, `..._hud_setting_test_run`, `..._detects_hud_hidden` | Hide the HUD from a settings file of its own (in `$SHIP_HOME`): the HUD is hidden at the N64's speed, and shown at full speed, as the tests run. Each control is the other way round. Linux only. |
| `dev_match_window_crash` | The crash report also works with a window. Linux only, and not in the asan build. |
| `dev_match_window_no_screen`, `..._detects_no_archive` | Without a screen the program says so and ends with 77, as on a machine without a screen or without OpenGL, where CTest lists the window tests as skipped. A fault of the program's own, a missing `f3d.o2r`, must fail instead. |

The window tests show no window: SDL draws out of sight (`SDL_VIDEO_DRIVER=offscreen`). A test gives the Match
Inspector's and the Player Console's commands with `--window-command`, for the tests only, which runs one command of the
window's console when the window opens. They make no sound either:
they set `SDL_AUDIO_DRIVER=dummy`, as CI and the Windows host build do, which only LibUltraShip's SDL sound player
obeys. So whenever `SDL_AUDIO_DRIVER` is set, `StartLibUltraShip` (`src/context.cpp`) starts the SDL player, on
Windows too, where LibUltraShip would otherwise play through WASAPI, and leaves the settings file naming the player
it named before (`Window.AudioBackend`, or none); a player who never sets the variable gets LibUltraShip's own
choice. The test `sound_backend` checks it. The window tests that run at full speed or capture frames also start
with the graphics settings' starting values ([above](#graphics-settings)), whatever the build folder's settings file
holds. `tests/dev_match/window.py` makes those checks that look at the program from outside. Seven tests need no ROM:
`draw_switches` hides nodes of a made-up scene and looks for every byte afterwards (only with game code), `retrace_clock`
runs the clock with a time of its own, on displays of several refresh rates and in slow motion,
`man_records` reads made-up men's records as the Match Inspector does, `man_events` makes up what the Player Console
hears of, `frame_blend` blends made-up frames for 60 pictures a second, `frame_chain` chains made-up lists, and
`frame_capture` captures made-up lists, among them broken ones that it must refuse: one that leads into a segment that
is not set, and one that never ends.

## The player's launch

`final-mutiny` started with no developer option is the game as a player starts it, by double-clicking it or from a
terminal: from a natural boot, in its window at the N64's speed, with its sound, until the window is closed. It is the
developer boot ([below](#the-developer-boot)) with no frame limit, no progress lines, the game's controllers from the
window, its save file, and the splash screen ([below](#the-splash-screen)). It runs from the game's archive,
`nomercy.o2r`, which it writes itself, once, from the player's ROM (`src/first_launch.h`, `src/first_launch.cpp`; done
Turnbuckle Dive's way):

1. **The folder.** The port keeps its files in LibUltraShip's app folder: the folder that holds the program, or
   `$SHIP_HOME` on Linux when it is set (Windows always keeps the program's folder). The archive, the save file
   `final-mutiny.flash`, the settings `final-mutiny.cfg.json`, ImGui's `imgui.ini`, the console log
   `logs/final-mutiny.log` (6, below) and the error log `final-mutiny-errors.log` are all there, never in the current
   folder. For a build from source that is `build/debug` (`build\windows-debug` on Windows). On Linux, when
   `$SHIP_HOME` is not set and the program's folder cannot be written to, the program sets it to
   `~/.local/share/final-mutiny` (`$XDG_DATA_HOME/final-mutiny` when that is set), as the AppImage's launcher
   `packaging/AppRun` does, and says so (`first_launch_choose_folder`).
2. **A ROM given** (the first argument, or `$FM_ROM`): it is loaded and checked. The archive is written from it when
   the folder has none, or one that cannot be used (written in another format, from another ROM, or damaged), and the
   game then runs from the archive.
3. **No ROM given:** the archive in the folder, when it can be used. Otherwise the program looks for the ROM under any
   name ending in `.z64`, `.n64` or `.v64` (of the ROM's 32 MiB) in the folder, in the folder that holds the AppImage
   (`$APPIMAGE`, which the AppImage's runtime sets; without an AppImage, the program's folder) and in the current
   folder, each once, then, in a build made beside the decompilation, at its `baserom.z64`; the first whose SHA-1 is
   the supported ROM's is used as in 2. So the ROM beside the AppImage is found even when that folder is read-only and
   the files go to `~/.local/share/final-mutiny`. With none, it says where to put the ROM (beside the AppImage, for
   the AppImage) and ends with exit code 1.
4. **A folder it cannot write to:** when the chosen folder cannot be written to either (`$SHIP_HOME` naming such a
   folder, or on Windows a program in Program Files), the program says so and stops with exit code 1 before it reads
   the ROM. When the archive alone cannot be written (a full disk), the game runs from the ROM this time, and the
   program says why.
5. **Messages.** Started without a terminal, a player could not read what the program prints, so the problems of the
   player's launch (no ROM, a ROM that is not the supported one, an archive it could not write, a folder it cannot
   write to or one it chose instead, no screen to open the window on, a window that could not be opened) also show in a
   message box, unless `--headless` is given.
6. **The console log** (`src/console_log.h`, `src/console_log.c`). In its window the player's launch writes what it
   prints (the ROM's lines, the archive's writing, the overlay notes, a crash report) and LibUltraShip's lines (info and
   above in a Release build, debug and above in a Debug build) to `logs/final-mutiny.log` in the folder. The file
   starts with `Final Mutiny log: version ..., started ...`. The lines printed before the log can open, which needs the
   folder chosen, come next, word for word as the console shows them: `Final Mutiny VERSION`, `Folder: ...` and, on
   Linux when the program's folder cannot be written to, the note that says where the files go instead
   (`console_log_print_line` keeps them until the log opens; the console gets each once). The logs of the last ten starts
   are kept, so that a crashed run's log survives the next starts and Resets: the last run's becomes
   `logs/final-mutiny-previous.log`, the one before it `-previous-2.log`, and so on to `-previous-9.log`. F1, Debug,
   Log level chooses which of LibUltraShip's lines are written, from Trace (all) to Off, at once and from then on
   (`gLogLevel` in the settings file, `src/log_level.cpp`); "As built", the default, is the build's own level above.
   The game's own lines always print, and the tests' runs that start from the default settings ignore it. One program
   writes the file: LibUltraShip's lines reach it through the standard output (`GameLogger`, `src/context.cpp`), so
   its logger opens no file of its own then. How the output reaches the file depends on where it goes:
   - Linux (the AppImage, the Deck, a terminal, a test's pipe): stdout and stderr write both to where they went and to
     the file (a tee), so a terminal and a pipe see what they saw before.
   - Windows, a console (a double-click, which opens the program's console window beside the game as in v0.0.1; a
     terminal; Visual Studio): `final-mutiny.exe` is a console program in every build. stdout and stderr go into
     a pipe, and a thread of the log's copies what comes out of it to the file and to the console, so the console shows
     the lines as they are printed. A crash report first stops the thread and copies what is still in the pipe into
     the file, so the lines printed before the crash come before the report; then it writes the report to the error
     log and the console log, and only then to the console, which gets those last lines first. A console can hold
     its writers back (a selection in its window, or Pause), and the report still reaches both files then. Closing the
     console window ends the game, as Windows ends any console program then.
   - Windows, started without a console of its own (no standard output at all): stdout and stderr go into the file.
   - Windows, stdout a pipe or a file (the tests, a redirect): the output is left as it is; the file gets its header and
     a crash report, and not the lines printed before it opened either.
   Headless runs, the developer modes, `final-mutiny-match`, the viewer and hello have no console log, and their
   LibUltraShip log is the one LibUltraShip writes itself. A log file that cannot be opened, such as one that another
   program of the port is writing, leaves the game running without it.

The archive is written once and takes a few seconds; the program says so before it starts. From then on the program
needs no ROM. The developer modes (`--dev-boot`, and `final-mutiny-match`) keep reading the ROM itself.

For the tests, `--headless --frames N` runs the player's game without its window for N frames and ends with
`Stopped after N frames (--frames)`; `--frames N` alone stops it after N frames in its window. `--headless` without
`--frames` is refused, so that a run without a window always ends. The test `first_launch`
(`tests/first_launch/check.py`) runs the player's launch in a folder of its own: with no ROM anywhere
(`$FM_NO_DECOMP_ROM` leaves the decompilation's `baserom.z64` out of the search, for the test only), the first launch
with the ROM given, the next without it, an archive with one byte damaged, one cut short with the ROM in the folder
under another name, archives of another format and from another ROM, a `$SHIP_HOME` it cannot write to, a ROM that is
not the supported one, and the game in its window, which must write every file into the folder and what it printed
and LibUltraShip's lines into its console log, the version and folder lines right after its header; the same with the
log level at Warning, which must leave LibUltraShip's info lines out and the game's own in; then a new version
in the same folder (the save kept, the last console log kept as the previous one), Steam's "Exit game" (SIGTERM: the
save whole), the program started from another current folder with no `$SHIP_HOME`, a program folder that cannot be
written to (the files in `~/.local/share/final-mutiny`, and the note that says so in the console log after the version
and folder lines), and the program started through `packaging/AppRun` with `$APPIMAGE` naming a stand-in
AppImage in a read-only folder that holds the ROM (the ROM found there, the files in `~/.local/share/final-mutiny`).
Its controls `first_launch_console-log` (`$FM_CONSOLE_LOG_FILE_ONLY`, for the test only, keeps the printed lines out
of the file), `first_launch_sigterm-unhandled`, `first_launch_dev-boot`, `first_launch_ship-home`,
`first_launch_appimage-unset` and `first_launch_log-level-wrong-name` (the log level under a name that the program does
not read) plant a fault that the console log's step, the last four steps and the log level's must find. The test is
for Linux: elsewhere it is skipped (77), and the Windows player's launch is checked by hand (release.yml checks its
message without a ROM). The test `console_log` (`tests/console_log/main.c`, no ROM) checks each way of copying the
output into the file on its own system, Linux's tee, and Windows' redirect and console tee, that the lines printed
before the log opened come right after its header, and that a crash report comes after every line printed before it,
also in the console log and the error log while the console holds its writers back (a pipe that nobody reads until the
test lets it go), that 12 runs leave the last ten runs' logs, each under its number, and on Windows that a program
without any output leaves no handle to its log open (after a Reset the new start could not open it), with its controls
`console_log_no-copy`, `console_log_console-first` (the old order, the console before the files, planted: the held
console keeps the report out of the files), `console_log_one-previous` (one older log kept) and, on Windows,
`console_log_log-held` (a handle left open); on Windows, `windows_subsystem`
(`tests/windows_subsystem/check.py`) checks that `final-mutiny.exe` and the developer programs are console programs in
every build, with its controls
`windows_subsystem_wrong` (a GUI `final-mutiny.exe` expected) and `windows_subsystem_planted-gui` (a copy of
`final-mutiny.exe` made a GUI program).

## The developer boot

`final-mutiny --dev-boot FRAMES` starts the game as the N64 does, from its main loop (`func_80026888`), and stops
after FRAMES frames. It is the game's own program, the one a player starts ([The player's launch](#the-players-launch)),
with a developer option; the developer match is a program of its own, `final-mutiny-match`, built beside it, because
the two link other game files and variables. `final-mutiny` (`cmake/boot.cmake`) links the decompilation's set `boot`,
the whole game (the main program, overlay 1, the front end, overlay 2, the logos, the intro and the title, overlay 3,
the menus, overlay 4, the match, and overlay 5, the Smackdown Mall and create-a-wrestler) and its map
`port/game_vars_boot.tsv`. The decompilation's smaller sets
`devboot` (up to the title) and `menus` (without overlay 5) are no longer built here; their tables stay in the
decompilation for its own checks. The match program and its tests stay as they were. Done Turnbuckle Dive's way (its `--dev-boot`).

```
./build/debug/final-mutiny --dev-boot 0                  # in a window, until it is closed
./build/debug/final-mutiny --dev-boot 3000 --headless    # 3,000 frames without a window, as fast as it goes
./build/debug/final-mutiny --dev-boot 5200 --headless --pad-script tests/dev_boot/route1.pads
                                                          # through the menus into a match (route 1)
```

What it does (`src/dev/dev_boot.c`):

- In a window, the splash screen comes first, in place of the legal screen and the THQ and JAKKS logos, unless
  `--no-splash` is given or F1's Boot setting says otherwise; runs with logs, pad files, pad scripts, random buttons,
  `--capture`, `--full-speed` or `--window-commands` leave it out ([below](#the-splash-screen)).
- The main loop loads overlay 1 into slot 1 and overlay 2 into slot 2 and runs overlay 1's entry, which runs overlay 2's
  screens. `src/overlay.c` gives each overlay its variables at its load and remembers which overlay each slot holds;
  `func_800007AC` asks it which entry to call (the decompilation's `port_loaded_overlay`).
- It prints each overlay load with the frame and the game's random seed, a line every 60 frames, and how it ended.
- Without a button pressed, the N64 runs overlay 2 for about 3,500 frames (hand-off 7021 of Project64's recording);
  then the title's wait runs out and the main loop loads overlay 3, the menus (frame 4167 here), which show the title
  with PRESS START and after 915 frames start the attract demo, a match (overlay 4), as the original does. Pressing
  Start on the title goes on into the menus: with the presses of `tests/dev_boot/route1.pads` (Exhibition, Single
  Match, 1P vs CPU, The Rock against The Rock), through the versus screen (overlays 1 and 2 again) into the match and
  its "FIGHT!". From overlay 3's load on, each screen comes the same number of frames later as in the original.
- On the main menu's Commissioner page (R, R), Smackdown Mall loads overlay 5 into slot 2 beside overlay 1, at the
  original's frame: the Mall's menu (Superstar Options, Shop, Data) and, below it, create-a-wrestler.
- The error log, `--error-log FILE` (else `dev_boot_errors.log` in the `--capture` folder, else in the current folder;
  an older error log there is emptied, any other file of that name refused), says what went wrong or was skipped, each
  line with the frame the game was making: each overlay load, each `port_fatal` message (a stand-in's too), each
  resource the game loads that `src/res_convert.c` has no kind for, a crash's report (the same as on stderr, with the
  overlays in the slots; under the sanitizers a line that points to their report on stderr) and how the run ended.
  Every line reaches the file at once, so it is whole up to the moment the program ends (`src/error_log.h`).
- The game's saves are kept in a save file, `final-mutiny.flash` beside the program ([below](#the-save-file)), in a
  window; a run without a window, or with its buttons from a pad file, a pad script or `--random-pads`, has none
  unless `--save-file FILE` gives one. The Controller Pak and the Transfer Pak answer "no pak" (`src/game_saves.c`).
- Controller 1 is plugged in. Its buttons come from `--replay-pads FILE`, else `--pad-script FILE` (frames counted from
  the boot), else the window's controllers; `--record-pads FILE` saves every read. The files are those of the
  developer match ("Pad files and pad scripts" above).
- `--capture FOLDER --capture-frames N,N-N` writes the display lists of those frames, and with a window their pictures;
  `--res-log FILE` every resource loaded, with its frame; `--no-idle-randoms` leaves out the random number of each frame,
  as Project64's recordings of the boot are made (`nm_boot.js`), so that the seeds can be compared.
- `--random-pads SEED` plugs in all four controllers and presses random buttons on them from the boot on, Start too
  (`src/dev/dev_pads.h`), for soak runs: the game wanders through the title, the menus, matches, the results and the
  Smackdown Mall. A pad script presses on top of them.
- For comparisons with a recording of `nm_boot.js`: `--seed-log FILE` writes the seed at every frame, as the
  recording's `handoffs.txt` has it at each frame's hand-off; `--hand-over FILE` writes, each time overlay 4 loads,
  what the menus have handed over to the match, field by field as the recording's `match_N.txt`
  (`src/dev/hand_over.h`); `--seed-at-menus SEED` sets the seed when overlay 3 first loads. The logos and the intro run
  ahead in Project64 (the PC reaches the menus 670 frames later), so the random numbers drawn before the menus differ
  from some point on; from the menus on both take the same frames, and with the recording's seed there the two runs
  can be compared frame by frame.

The test `dev_boot` runs 3,000 frames without a window; `dev_boot_menus` runs on without a button pressed into the
attract demo, `dev_boot_route` along route 1 into the match, `dev_boot_route2` along route 2 into the Smackdown Mall
and `dev_boot_route3` along route 3 to Clone a Superstar: `tests/dev_boot/route.py` checks that the overlays load in
the original's order, each at its frame, that from overlay 3's load to the end of Project64's recording of the same
presses (a little into the match, or on the last screen) the game's random seed at every frame and the resources it
loads, their ids in order and each at the original's frame + 670, are the original's, and that the error log holds no
crash, stand-in or `port_fatal` line. A few songs come a frame or two later than in Project64 (route.py's
`MUSIC_LATER`): the next song waits for the old one to fade out, and Project64's music player ticks about 9% more often
than it retraces, and on while it loads, which the PC does in no time; the PC's player ticks once a retrace, as a
console's (`src/game_sdk.c`, "Sound"). Where such a song comes in the original's frame but after the frame's other
resources (create-a-wrestler's menus' song, which Project64 loads before overlays 1 and 3 and the PC after them), the
check puts it back ahead of them.
The runs are made as the recordings were: without the random number of each frame (`--no-idle-randoms`) and from the
recording's seed at overlay 3's load (`--seed-at-menus`). Its controls:
`dev_boot_route_detects_missing_press` drops one press, and the check must find that the route no longer reaches the
match; `dev_boot_route_detects_other_wrestlers` picks other wrestlers, which keeps the overlays' frames, and the check
must find the other resources; `dev_boot_route_detects_late_song` checks route 1 as if its match's song came at
Project64's frame, and the check must find that one resource a frame late; `dev_boot_route2_detects_missing_press` drops the first R, so overlay 5 does not load;
`dev_boot_route3_detects_other_screen` drops the press down, so Edit a Superstar opens instead and the check must find
the other resources. `dev_boot_championship` and `dev_boot_survival` go from the main menu's Single Play page into the
first match of Championship (through the chapter's story, overlays 1 and 2, and the rules, overlay 3 again) and of
Survival (through the arena's introduction); `dev_boot_round_trip` ends route 1's match from the pause menu (Quit
Match, Yes: a draw), goes back to the menus and on into a second match. Survival's three opponents and the arenas'
camera shots come from random numbers, and with the recording's seed at the menus they are the original's too. Their
controls drop the R, the press down and the press up (the answer stays No), and the check must fail.
`dev_boot_create_wrestler` makes a wrestler in create-a-wrestler and takes him into a match: Create a Superstar in the
Mall's Superstar Options, the first empty slot, the editor's default choices saved, out of the Mall (overlays 1 and 3)
to Multi Play's Exhibition, and on Superstar Select's page EDIT 1 the new wrestler for both sides, through the versus
screen into the match. Its control, `dev_boot_create_wrestler_detects_missing_press`, drops the press down, so Edit a
Superstar opens instead and the check must fail. `dev_boot_mall_edit`, `dev_boot_mall_shop` and `dev_boot_mall_data`
go into the first screen of the Mall's Edit a Superstar, Shop and Data. The original's recording of Data was made with
a Controller Pak in Project64, which asks to create a note, while the port has none and says so: the seeds and the
resources are the same. Their controls drop the first R (overlay 5 does not load) or the press down (Superstar Options
opens), and the check must fail.
`dev_boot_other_program` and `dev_boot_match_option` check that each program runs its own mode.

Multi Play's other match kinds have a test each, `dev_boot_multi_NAME`, with the presses of `tests/dev_boot/NAME.pads`
(route.py's docstring lists them): Exhibition's `tag`, `triple_threat`, `handicap` and `cage`, and the main menu's
`royal_rumble`, `pay_per_view`, `king_of_the_ring`, `guest_referee`, `ladder` and `ironman`, each with The Rock for
every wrestler, RAW is WAR and the default rules, into its match. The check is route 1's, against Project64's runs of
the same presses. `pay_per_view` also captures the display lists of two frames of the entrances (`--capture`), so that
the lists are followed as the window's drawing follows them. Each control, `dev_boot_multi_NAME_detects_missing_press`,
leaves out the first press down, so the menus open another match kind or entry, and the check must find it.

`dev_boot_demo` compares the attract demo with the original's recording `n64/run5_demo` (no button pressed, the random
number of each frame left out, 595 frames into the demo's match): the seed's first 438 values from the boot (as far as
they do not depend on the intro's times), and from overlay 3's load on, started from the recording's seed there, the
seed at every frame, the ids of the resources in their order (their frames in `dev_boot_menus`, whose recording has
them) and what the menus hand over to the match. Its control,
`dev_boot_demo_detects_idle_randoms`, keeps the random number of each frame, and the check must find the other seeds.
`dev_boot_soak` runs 3,000 frames with random buttons (`tests/dev_boot/soak.py`) and fails on any crash, hang,
stand-in, `port_fatal` or sanitizer line in the error log; its controls plant a stop by `port_fatal` at frame 100
(`dev_boot_soak_detects_fatal`, `--fault fatal`) and, without the sanitizers, a crash there
(`dev_boot_soak_detects_crash`, `--fault crash`; both options are for the tests), which the check must find. Longer
soak runs are the same command with more frames:

```
python3 tests/dev_boot/soak.py soak build/soak ./build/asan/final-mutiny --dev-boot 10000 --headless \
    --random-pads 1
```

`dev_boot_window_asan` and `dev_boot_window_asan_menus` (Linux) draw the boot in a window out of sight, to the intro's
zoomed pictures (frame 889) and into the menus to a wide text (`tests/dev_boot/menu_texts.pads`). They are there for the
asan build, where no wrong read may be reported as the game's lists are drawn. Their controls, in the asan build only,
leave out the bytes that follow each block of the game's heap (`--fault heap-exact`), and then the read of a texture
past its block must be reported (`tests/dev_boot/asan_read.py`).

### The splash screen

F1, Enhancements, Boot chooses how the game starts in its window: the player's launch and `--dev-boot`. The settings
file keeps the choice as `gBootScreen` (Turnbuckle Dive's name). It applies from the next start; `--no-splash` gives
the original boot for one start, whatever the setting says. Done Turnbuckle Dive's way (its `src/splash.cpp`,
`src/splash_faces.c` and Boot setting), for No Mercy's logos.

| Choice | Value | What happens |
| :-- | :-- | :-- |
| Original: the legal screen and the THQ and JAKKS logos | 0 | As on the N64: the legal screen, THQ, JAKKS, then Asmik Ace and AKI. |
| Final Mutiny: the spinning cube | 1 (the default) | The port's splash screen in place of the legal screen and the THQ and JAKKS logos; then Asmik Ace and AKI. |

**What it shows.** It fades in from black and shows a cube turning and rocking above the words "FINAL MUTINY" and "A
NATIVE PORT", with "PRESS START" blinking, on Turnbuckle Dive's dark-blue bands, then fades out to black. It lasts 240
window frames at 60 a second (four seconds), its two fades of 20 frames included. Any button of any controller starts
the fade-out early; a button already held when the splash starts counts only once it has been let go. Closing the window
during the splash ends the program before the game starts ("the window was closed during the splash"), with exit code 0;
a `--dev-boot FRAMES` run with a frame limit fails then, as when its window is closed at any other moment. The splash is
not part of the game: it is the port's own drawing (`src/splash.cpp`), one display list per window frame that Fast3D
runs in the game's 480x240 picture: the bands, the cube in perspective with a depth buffer, each side shaded by how much
it faces a light in front, above and to the left, and the text in a 5x7 dot font of the port's own.

**The cube's pictures** (`src/splash_faces.c`) are made from your ROM each time the program starts; nothing of the ROM
is in the repository. Kane is wrestler 4. The game loads his mask as texture 0x2652 with palette 0x2651 for his costumes
0, 2 and 3 (red, black and silver) and as 0x2650 with 0x264F for costume 1 (mostly red); which body part each one is was
read from the pictures, not traced in the code. Both are CI4 textures, 32 texels wide and 64 high, transparent around
the mask. The four sides wear 0x2652: in its own red, and in blue (hue 220 degrees), green (120) and purple (280). The
top, which the cube's tilt always shows, wears 0x2650 in its own red, and the bottom, which it never shows, the same.
The colour changes in the palette alone, so the mask keeps its shading: each palette colour whose saturation is above
0.25 (the reds) takes the side's hue and keeps its saturation and value, and the greys, the blacks and the silver stay.
Each side is 64x64, and the mask is stretched across all of it, edge to edge: the program finds the mask's opaque box
(the smallest rectangle holding every texel whose palette colour is opaque; in both masks columns 0 to 31 and rows 9 to
58, 32 by 50), and each texel of the side takes the box's nearest texel (column left + x * width / 64, row top + y *
height / 64; no blending). Where the mask is transparent the side has a dark tint of its colour; a mask with no opaque
texel is refused like a texture of the wrong shape. The textures are loaded with the game's own loader: the resource
tables are built for it (`res_tables_open`, the game's `func_80003AB0`) and given back afterwards, with the heap blocks
the loader freed, so the game starts with the heap as it would without the splash; the game builds the tables again
itself when its main loop starts. If a texture is not what the splash expects, the program prints why and the boot is
the original.

**What happens after it.** The game then starts from its boot and makes every frame, as without the splash, but the
window leaves out those before the Asmik Ace logo: they run unseen, as fast as the game makes them (a fraction of a
second), with nothing drawn, no wait for the retraces and the sound thrown away (`match_window_unseen`). The window
shows the game from the first frame in which the game itself has that logo whole: `opening_shows_asmik_ace`
(`src/dev/dev_boot.c`) reads, before each frame is drawn, the row of the opening's scene (`D_8014B6A0`, 0: it starts in
`func_801178A0_ovl2`, and `func_8011A428_ovl2` moves it on), and of the pictures of that scene (`D_8015C908`) the Asmik
Ace logo's alpha, which must be 255, and the JAKKS logo's, which must be 0. `func_801190D4_ovl2` (case 2) sets them by
the scene's time. Today that is frame 319 (`BOOT_LOGOS_END`, `src/dev/dev_boot.h`); the frames before it are all one
scene, whose four pictures cross-fade:

| Frames | What the game shows |
| :-- | :-- |
| 1 to 94 | the legal screen |
| 95 to 126 | its cross-fade into the THQ logo |
| 127 to 190 | the THQ logo |
| 191 to 222 | its cross-fade into the JAKKS logo |
| 223 to 286 | the JAKKS logo |
| 287 to 318 | its cross-fade into the Asmik Ace logo |
| 319 to 382 | the Asmik Ace logo, then its cross-fade into AKI |

No sound plays before frame 574, where the intro's song starts. So the Asmik Ace logo follows the splash, and the game
is in the state it would be in without it: the same overlays at the same frames, the same random seed, the same save
and error log. During the unseen frames the game gets no button of the window's controllers, and after them the
buttons stay released for the game until every one has been let go, so that the button that ended the splash does not
press on the Asmik Ace logo (Turnbuckle Dive only leaves them out of the unseen frames): a new press of A or Start ends
the opening (`func_80106AB0_ovl2`), and Asmik Ace, AKI and the intro would be left out. These are the PC's frames: the
PC runs some 32 frames behind the N64 by then. A fix of that timing gap would move the logo to another frame; the splash
follows it, and `dev_boot_logos_end` fails until `BOOT_LOGOS_END` and the table are put right. If the game never shows
the logo whole, the window shows the game from the opening's next scene, or from frame 600, and the program says "the
splash found no Asmik Ace logo".

**When there is none.** Besides the setting and `--no-splash`, the boot leaves the splash out of every run that a test
or a comparison makes, so that their runs stay as they were: without a window, with a pad script, a replayed or
recorded pad file or random buttons (Turnbuckle Dive's conditions are a window, the setting, no pad script and no
replay), with `--capture`, at `--full-speed`, with `--window-commands`, with a resource, seed, sound or hand-over log,
and in the player's launch with `--frames`.

**The tests.** `dev_boot_logos_end` (`--logos-check`, for the tests) checks at the last task of frames 318 and 319 that
319 is the first frame with the Asmik Ace logo whole, in the opening's first scene, with the JAKKS logo gone; its
control `dev_boot_logos_end_detects_early` (`--fault logos-end-early`) checks one frame early and must fail. It asks the
same function as the splash. No test moves the logo to another frame: the scene's time comes from the game's own clock,
which only a change of the decompilation could move.
`splash_faces` (`tests/splash_faces/main.c`) checks the five faces against Kane's masks, decoded, boxed and stretched by
code of its own, and that each face's four border lines hold texels of the mask; its controls `splash_faces_shifted` and
`splash_faces_centred` expect other hues and the old layout (the mask unstretched in the middle 32 columns).
`tests/dev_boot/splash.py`, on Linux in a window out of sight: `dev_boot_splash_same` runs the boot to overlay 3 (frame
4167; 700 frames under the sanitizers) at full speed with the splash (`--force-splash`, for the tests, turns it on in a
run that leaves it out) and without it, and checks that the splash handed over at frame 319, that the window showed 318
pictures fewer and that the overlay loads, the seed log, the error log and the save file are the same (its second
control, `dev_boot_splash_same-wrong-picture`, hands over at the JAKKS logo, `--fault splash-ends-on-jakks`, and must
fail); `dev_boot_splash_picture` saves the splash's frame 147
(`--splash-picture FILE`, for the tests) and looks for the red top, a recoloured side and the gold name;
`dev_boot_splash_setting` checks the setting's default, `gBootScreen` 0, `--no-splash` and `--window-commands`;
`dev_boot_splash_closed` closes the window one second into the splash. Each has a control that must fail.

### The save file

The cartridge keeps No Mercy's saves in 128 KiB of *flash*, memory that keeps its bytes without power: the options,
the created wrestlers, the stables and the progress of the game's modes. On the PC the chip is a block of memory in
`src/game_saves.c`, and the save file keeps it between runs, as Turnbuckle Dive keeps its SRAM.

1. Before the game runs, the program reads the save file into the chip. The game finds its save there, as on a
   cartridge.
2. With no file, the chip starts erased (every byte 0xFF). The game then makes a new save with its defaults, as a new
   cartridge does, and the file is made.
3. A file that cannot be read, or whose size no flash save has, is left alone. The program says so on stderr and in the
   error log, starts with an erased chip, and never writes that file.
4. At the end of each frame in which the game has written to the chip or erased part of it, and when the run ends, the
   program writes the whole chip to the file. A save that takes the game several writes reaches the file once.
5. It writes to `final-mutiny.flash.new` first, sends it to the disk, then renames that over the save file in one
   step (`src/file_replace.c`), so a program stopped while writing, or a machine that loses its power, never leaves
   half a save.

The file holds the chip's bytes in the N64's byte order, as the game's code writes them (the decompilation turns the
numbers of each page on the way to the chip and back: its docs/port.md, "The save's byte order"). So it is the
original's flash byte for byte after the same actions, and an emulator's save can be used:

- A Project64 save (`Save/WWF No Mercy.fla`) can be used as the save file as it is: copy it to `final-mutiny.flash`,
  or give it with `--save-file`. Project64 keeps each 32-bit word with its 4 bytes the other way round, and writes the
  file only up to the last page the game wrote. The program knows such a file (a multiple of 128 bytes, up to
  128 KiB) by the game's header page, which reads right only with the words turned round. It turns the words round,
  keeps a copy of the file as it was (`FILE.project64`, or `FILE.project64-2` and on when that is there already), and
  then writes the save file at once in the N64's order. A shorter file without such a header page is refused, as a
  damaged one.
- `tools/flash_save.py to-project64 final-mutiny.flash "WWF No Mercy.fla"` makes a Project64 save from the save file,
  and `from-project64` does the other way.

To start from no save, close the program and delete `final-mutiny.flash`. The program keeps it in LibUltraShip's app
folder, the folder that holds the program (or `$SHIP_HOME` on Linux, when it is set), beside `final-mutiny.cfg.json`:
for a build from source, `build/debug`.

The tests `dev_boot_save_...` (`tests/dev_boot/save_file.py`) run the boot without a window with `--save-file`:
`missing` (no file: the new save is in the file afterwards, with the game's header page in the N64's order),
`damaged` (a file of 1,000 bytes is refused, said so and left as it was), `round-trip` (a wrestler made and saved with
`create_wrestler.pads`; a second run with the same file along `created_wrestler_match.pads` has him on both sides of
its match), `project64` (the first run's file as Project64 would write it, short and whole, read in and its copy kept,
the file then in the N64's order; the second run has the wrestler) and `atomic` (the options changed and saved with `save_options.pads` and `--fault
save-write`, which stops the program with half the chip in the `.new` file: the old file is unchanged and the next run
reads it). Their controls must fail the check: without `--save-file` no file is made (`missing-no-option`); a file of
128 KiB of junk is taken and written over (`damaged-whole-size`); the second run with no save has other wrestlers
(`round-trip-fresh`); a short file in the N64's order is refused and the game finds no save
(`project64-unturned`); without the fault the options reach the file (`atomic-no-fault`).

## The sound

The game plays its songs and effects with Nintendo's music library libmus (a release close to 3.14), which the port
replaces with its own player, `src/audio/music.c`, written from the decompiled libmus functions
(`src/main/func_80026D40.c` to `func_8002A614.c`; each function of the player names the one it follows). It reads the
game's banks and songs where the game loaded them, big-endian, runs the songs' and effects' commands, and drives the
synthesizer through the six calls of n_audio that libmus makes (`MusicVoices` in `src/audio/music.h`). It ticks once a
retrace, before the game's threads go on, as the N64's audio thread runs it; the game waits on it (a song stopped with
speed s ends after s + 1 ticks; the next song starts 15 frames after the old one has ended).

How it was compared with the original (Project64, the decompilation's step 18 notes; the recordings hold sound made
from the ROM and stay outside this repository):
- `nm_sound.js` records in Project64 the game's libmus calls and their answers, libmus's synthesizer calls and the
  audio buffers, each with the number of player ticks so far (`calls.txt`, `audio.raw`, the songs as started).
- `music_replay DIR OUT` (`tests/music/replay.c`) plays the recording's game calls on the port's player, each between
  the same two ticks, and writes the answers and synthesizer calls in the recording's format; `tools/sound_compare.py
  DIR --port OUT` compares them line by line. Along route 1 into the match (13,127 ticks) all 22,136 synthesizer calls
  and all 491 answers are the original's; to frame 8000, 3,400 frames into the match, all 30,892 and 632. With the
  synthesizer, `music_replay --sound WAV DIR OUT` also makes the sound, in the recording's own audio frames, so that it
  lines up with the recording's sample for sample: every 5 seconds of it is alike the original's (0.98 at the least,
  0.999 on average) and as loud (within 0.1 dB). `ctest -R music_replay` does this when `FM_SOUND_RECORDING` names such
  a recording (skipped otherwise); its control `music_replay_detects_pitch` writes one pitch off and must fail.
- `final-mutiny --dev-boot ... --sound-log FILE` logs the game's calls and answers on the PC with their frames, and
  `tools/sound_compare.py DIR --game FILE` compares them with the recording's frame by frame from overlay 3's load (the
  original's frame + 670, as `tests/dev_boot/route.py` counts them). Along route 1 the calls and answers are the
  original's but at the two overlay loads (the versus screen, the match), where Project64's player ticks on while the
  game loads and the PC loads in no time, so a fade has ended there in Project64 and not yet on the PC (the game then
  asks and stops once more, and the next song comes a frame later: route.py's `MUSIC_LATER`).

To hear the synthesizer by itself, a sample at a time, F1's Debug menu has the Sound Test
([above](#the-sound-test)).

## Tests of the match's parts

None of them opens a window, and each planted mistake, a test of its own, must be reported:

| Test | Source | What it does |
| :-- | :-- | :-- |
| `slots` | `tests/slots` | The handles' rules, also from several threads. No ROM. |
| `game_heap` | `tests/game_heap` | The port's heap: new blocks hold zeros, freed ones keep their bytes, and the drawing may read the zeros that follow a block. In the asan build also that every other read there is reported, with two controls. No ROM. |
| `game_vars_fill`, `game_vars_tool` | `tests/game_vars` | The filling and `tools/game_vars.py`, on a small map of the test's own. No ROM. |
| `game_vars`, `game_vars_reload` | `tests/game_vars` | All variables after the fill, compared by a separate reader in Python; then overlay 4 loaded again after every variable was overwritten. |
| `game_sdk` | `tests/game_sdk/main.c` | The system and sound functions by themselves, the Rumble Pak's too, the music player on small banks and a song of the test's own. No ROM. |
| `music_replay` | `tests/music/replay_test.py` | The music player against a recording of the original ([The sound](#the-sound)); skipped without one. |
| `game_sdk_frame` | `tests/game_sdk/frame.c` | The same under the game's own render thread, animation reader, songs, controllers and Rumble Pak motors. |
| `save_order` | `tests/save_order` | The flash save in the N64's byte order under the boot's game files: the pages that the game's save code writes to the port's flash chip (numbers big-endian, the N64's checksums), the save read back, and the run's block of the save image, against values worked out from the assembly. |
| `res_convert` | `tests/res_convert` | Every resource of the match, of the developer boot, of the menus (overlay 3) and of create-a-wrestler (overlay 5), and the game's functions that read them (overlays 1, 2 and 5's too) beside the ROM's own instructions, which a small interpreter runs; the menus' backdrop tiles stay big-endian. |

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

## The game's archive

LibUltraShip ports run from `.o2r` archives: zip files of named files, which LibUltraShip opens and reads by path. The
port writes the game's archive, `nomercy.o2r`, itself, from your ROM: it already checks the ROM, has the game's own
unpacker (`func_80003D64`) and links libzip, the library LibUltraShip reads `.o2r` files with. Once the archive is
written, the game runs from it without the ROM. Only builds with game code and LibUltraShip have it.

Both programs take two options for it:

```
./build/debug/final-mutiny --extract build/nomercy.o2r                             # write it from the ROM, then stop
./build/debug/final-mutiny --archive build/nomercy.o2r --dev-boot 600 --headless   # run from it
```

`--archive FILE` goes with every other option (`--dev-boot`, `--dev-match`, `--res`, `--sound-dump`), and takes the
place of the ROM. The archive is made from your ROM, so like the ROM it never goes into a repository: keep it in a build
folder, which git ignores. Writing it takes about 3 seconds; it is about 27 MB, against the ROM's 32 MiB.

**What the archive holds** (`src/archive.h`):

| File in the archive | What it holds |
| :-- | :-- |
| `nomercy/res/XXXX` | One resource, as the game's loader has it once unpacked, in the N64's byte order. `XXXX` is its id in hex. 4,118 of the 19,458 resources are stored in the ROM more than once, byte for byte, so the archive keeps the 15,340 different ones once each. |
| `nomercy/res/index` | Six bytes per resource id: the id whose file holds its bytes (2 bytes), then the first 4 bytes the ROM has at the resource's start. |
| `nomercy/rom/low` | The ROM before the resources (0 to 0x1BD150): the game's code, its overlays and its data, which the port fills the game's variables and the overlays from. |
| `nomercy/rom/high` | The ROM from the resource table on (0x16C31D8 to the end): the table, the sound banks and the rest. |
| `nomercy/extract.txt` | The archive's format number (`format 1`) and the SHA-1 of the ROM it was written from. |

It has no LibUltraShip `version` file: LibUltraShip accepts an archive that has one only through the full resource
manager of a running game, and `extract.txt` says more.

**How it is written** (`archive_write` in `src/archive_write.c`): it refuses any ROM but the supported one; it finds the
resources stored more than once (a hash of each resource's stored bytes, and the bytes compared when two hashes match;
the first copy owns the file); it writes `extract.txt`, the two ROM ranges, one file per owning resource (a packed one
unpacked with the game's `func_80003D64`) and the index; and it writes to `nomercy.o2r.part` first and then renames it,
so an archive is never left half-written.

**How the game reads it** (`archive_open` in `src/archive_read.cpp`): it first reads every file of the archive once
through libzip, which checks each file's CRC-32, so that an archive damaged on the disk is refused rather than giving
the game wrong bytes (LibUltraShip's own reads do not report such damage). It then mounts the archive with a
LibUltraShip `ResourceManager` of its own, checks `extract.txt` (format 1, the supported ROM), the sizes of the ROM
ranges and the index, and builds the 32 MiB *ROM image* the game reads as if it ran from the ROM: the two ROM ranges,
each resource's first 4 bytes, and the whole of every resource stored unpacked. The rest stays zero, so the image is
marked *sparse* (`rom->sparse`). From then on the game's loader `func_80003C94` asks the port for each resource first
(`port_res_read`, declared in the decompilation's `include/port.h`), and the port copies the resource's file from the
archive, which must have exactly the size the resource table gives. A packed resource's heap block is still taken and
given back, so the game's heap sees the same traffic as from the ROM. Everything else reads the image as before: the
overlays, the game's variables, the sound banks.

Some of the game's code reads resource bytes without the loader, and the image keeps those bytes. A log of every ROM
read over all the developer boot's and developer match's tests showed these, and no other:

- `func_80003AB0` reads each packed resource's first 4 bytes, its unpacked size.
- `func_800119A4` reads the first 4 bytes of each animation, resources 0x2DD9 to 0x4473, all stored unpacked.
- The animation streams (`func_80011340`) read those animations 0x62 bytes at a time, through the cartridge's DMA.

Any other read of a packed resource's bytes stops the program, with a message that names the ROM address
(`port_rom_read` in `src/rom.c`), so a reader found later cannot get zeros without anyone noticing.

**How it is checked**: `archive_check` (`tests/archive_check/main.c`) writes the archive into the build folder, opens
it, compares the image with the ROM wherever the image holds ROM bytes, loads all 19,458 resources with the game's
loader from the archive and from the ROM and compares a SHA-1 of each run, and deletes the archive. Its controls must
each be reported: one byte of a resource's file changed (`archive_check_changed-byte`), one byte of the archive's file
damaged on the disk (`_damaged`), a stamp from another ROM (`_other-rom`) or of another format (`_other-format`), a
resource's file missing (`_missing-file`), and a read inside a packed resource in the image (`_read-inside`). The tests `archive_extract`, `archive_dev_boot_route` and
`archive_dev_match*` write the archive with `--extract`, run route 1 of the developer boot from it with the same
checks as from the ROM, and play a match from it that must write the same match log as from the ROM.

## Stepping through the game's code

A Debug build compiles the game's files without optimisation and with full debug information, so a debugger steps
through the decompilation's C as through the port's own.

```
./build/debug/final-mutiny-match --res 0x1EF
```

loads only resource 0x1EF (ids in decimal or in hex), and prints its size and first bytes. With a breakpoint in the
decompilation's `src/main/func_80003D64.c`, it stops in the game's unpacker. In VS Code, "Debug Final Mutiny: one
resource" asks for the id and does the same.

## Finding a fault in a match

Four tools help. All work with and without a window. The examples use the match without one,
`final-mutiny-match --dev-match --headless`.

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
report has no list of functions: it gives the address in the code and the address where the program starts. Their
difference added to 0x140000000, where a 64-bit .exe asks to be loaded, is the address that
`llvm-symbolizer --obj=final-mutiny.exe 0xADDRESS` (clang-cl's folder has it) turns into a function, file and line,
with the build's `final-mutiny.pdb` beside the .exe; a release's .pdb is kept with its run (docs/CI.md, "Releases").

**2. The asan build** finds the reads and writes outside a variable that do not crash, and C that has no defined
result. It stops at the first one, names the file and line, and then prints the same "Where" line:

```
cmake --preset asan && cmake --build --preset asan
./build/asan/final-mutiny-match --dev-match --headless
```

It does not see every wrong read. GCC guards only the 32 to 63 bytes behind a variable, and Clang more behind a large
one; a read further away lands in another variable and is not reported. Past a block of the game's heap it guards 1,024
bytes and more, except while a frame's display lists are drawn or captured (`src/game_heap.c`).

**3. The resource log.** `--res-log FILE` writes one line for each resource the game loads, in order, such as
`frame 12: resource 0x01EF`. Frame 0 is everything before the first frame. Each line is in the file at once, so the log
of a run that crashed is whole. Two logs compared with `diff` show the first load that differs. Code that wants to see
each load as it happens uses `res_log_watch` (`src/res_log.h`).

**4. gdb.** A match with the same seed is the same match every time, so stop it where the frame of the report starts:

```
gdb -ex 'source tools/gdb/man.py' -ex 'break port_set_frame if frame == 1234' -ex run \
    --args ./build/debug/final-mutiny-match --dev-match --headless
```

`man` prints the four wrestlers, one line each, and `man 1` one of them. `man task->unk2C` prints the one that a
pointer or one of the game's handles leads to. `tools/gdb/man.py` says what each value in the line is and where that
comes from. The records are `D_80159990`; in a game file, `print D_80159990[1]` shows the line and every field that the
file declares (not in a Clang build, which leaves that type out of the debug information).

A Debug build also knows the game's macros: stopped in a game file, `print RES_COUNT` prints 19458, and
`info macro RES_COUNT` says where it comes from. The game's C has no names for its flags yet; such tests are plain
numbers.

In VS Code, the Run and Debug view has "Match: in a window", "Match: no window", the second also with another seed and
with the asan build, where the debugger stops at the fault itself. All four load `man.py`: type `-exec man` in the Debug
Console. Build the asan one once before, or let VS Code do it.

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
