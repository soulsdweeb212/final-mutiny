# Continuous integration (CI)

Every time anyone pushes to GitHub (any branch) or opens a pull request, GitHub builds Final Mutiny on machines it lends
us, running Ubuntu Linux and Windows. On each it runs the tests and opens hello's window to check its picture, and a
second machine of each system builds it with the game's code from the decompilation, as a release does, and runs its
tests. This is called continuous integration, or CI. It catches mistakes that only show up on the other system, and it
proves that the code in the repository builds from nothing, without anything that happens to be installed on your own
computer.

Everything CI does is in [.github/workflows/ci.yml](../.github/workflows/ci.yml), and every step there has a comment.
CI uses the same CMake presets as a build on your own computer (see [CMakePresets.json](../CMakePresets.json)), so the
commands it runs are the commands you would type.

This page is adapted from Turnbuckle Dive's `docs/CI.md` (MIT, Copyright (c) 2026 soulsdweeb212).

## How it works

GitHub's service for this is called **GitHub Actions**. On every push it takes a clean computer, follows a written
recipe to build and test the project, and puts a green tick or a red cross next to the commit.

**The recipe file.** GitHub looks in the folder `.github/workflows/` of the repository. Each `.yml` file there is one
recipe, which GitHub calls a *workflow*. Ours is `.github/workflows/ci.yml`. A `.yml` (YAML) file is plain text laid
out like an outline: what is indented under a line belongs to that line. The indentation must be spaces, never tabs.

**When it runs.** The `on:` part of the file lists what starts a run. Ours has `push` (any push to any branch),
`pull_request` (someone proposes a change), and `workflow_dispatch` (a "Run workflow" button on GitHub).

**Where it runs.** For each job, GitHub starts a brand-new virtual computer, called a *runner*, named by `runs-on:`
(ours are `ubuntu-24.04` and `windows-2022`). It comes with common tools such as git, CMake and compilers, but nothing
of ours, and it is thrown away when the job ends. So if the project builds there, it does not depend on anything that
happens to be installed on one person's computer.

**Jobs and steps.** The file has four *jobs*, `linux`, `linux-game`, `windows` and `windows-game`. They run at the
same time, each on its own runner.
A job is a list of *steps* that run in order, top to bottom. A step is one of two kinds:

- `run:` types a command into the runner's terminal (bash on Linux, PowerShell on Windows), for example
  `cmake --preset debug`.
- `uses:` runs a ready-made step that someone published on GitHub, called an *action*. Ours use `actions/checkout`
  (gets our code), `actions/cache` (keeps files between runs) and `ilammy/msvc-dev-cmd` (sets up Visual Studio's
  tools). The text after `@` is the action's version, for example `@v7`.

**Pass or fail.** Every command ends with an *exit code*: 0 means it worked, anything else means it did not. When a
step's command ends with a non-zero code, the step fails, the job stops there, and the job is marked with a red cross.
That is why our checks end with a non-zero code when something is wrong: `ctest` does when a test fails, and
`hello --check` ends with code 2 when the picture is wrong and 1 when hello's own start-up checks fail. A crash fails
the step at once, and a hang is stopped by the step's time limit of 2 minutes (on Linux this shows as exit code 124).
On Windows the steps run in PowerShell, which reports only the exit code of a step's last command, so there every
command whose exit code matters has a step of its own, or is checked by the step itself.

**What happens after a push:**

1. You push a commit (from VS Code, or with `git push`).
2. GitHub reads `.github/workflows/ci.yml` and sees that `push` is one of its triggers.
3. It starts four fresh runners, two Linux and two Windows.
4. On each, the steps run in order: get the code, install the tools, configure, build, run the tests, check hello's
   picture.
5. Each job ends green or red. The commit gets a green tick only if all are green, and the README badge shows the
   result of the latest run on `main`.

**The cache.** Because runners are thrown away, anything built in one run is lost. The Windows job therefore saves
vcpkg's built libraries in GitHub's storage right after the Configure step, and both Windows jobs restore them at the
start of the next run, so they are not built every time.

**Safety.** The workflow needs no passwords or keys, and `permissions: contents: read` means it can only read the code.
No ROM or file from the game may ever be in the repository, so none can reach CI.

## Reading the results

- The badge at the top of the README says "passing" (green) or "failing" (red) for the latest run on `main`.
- On GitHub, the **Actions** tab lists every run. Click a run, then a job ("Linux (GCC)", "Linux (GCC), with the
  game's code", "Windows (clang-cl)" or "Windows (clang-cl), with the game's code"), then a step to see what it
  printed.
- **Run workflow** (on the Actions tab, after choosing "CI" on the left) starts a run by hand.
- From a terminal, GitHub's `gh` tool (`sudo apt install gh`, then `gh auth login` once) shows the same:
  `gh run list` lists the latest runs with their numbers, `gh run watch` follows one live, and
  `gh run view NUMBER --log-failed` prints what its failed steps printed.

## What each job does

The steps below have the same names as on GitHub.

**Linux (GCC)**, on Ubuntu 24.04:

1. *Get the code, with the LibUltraShip submodule*: the same as `git clone --recursive`.
2. *Install the tools and libraries*: the `apt` list from the README, plus `xvfb` (a virtual screen) and
   `libgl1-mesa-dri` (Mesa's software renderer), so hello can open a window on a machine without a screen.
   `apt-get update --error-on=any` makes the step stop with an error when a package list cannot be downloaded (plain
   `apt-get update` only warns, and the installs after it would then try each package in turn), and the step has a
   time limit of 10 minutes.
3. *Configure (preset "debug")*: `cmake --preset debug`. This downloads SDL3, ImGui and LibUltraShip's small libraries,
   and applies the fixes in `cmake/patches/libultraship` to LibUltraShip. CI has no copy of the decompilation and no
   ROM, so configure prints `ROM: none in ...` and `Game code: not built (no decompilation in ...)`, and the tests that
   need game code are not built ([GAME_CODE.md](GAME_CODE.md)), nor is the asset viewer ([VIEWER.md](VIEWER.md)).
4. *Build*: `cmake --build --preset debug`.
5. *Run the tests*: `ctest --preset debug`. The tests are, among others (README.md's table lists them all), `sha1`
   (known SHA-1 answers), `rom_order` (a made-up image in all three byte orders), `rom_missing` (the program starts
   with a ROM path that does not exist and must say "file not found"), `opengl_check` (how the program finds out
   whether OpenGL can draw, on SDL's dummy screen, which has none), `game_sdk` (the port's Nintendo and sound
   functions), `slots` (the handle table), `game_heap` (the port's heap for the game), `game_vars_fill` and
   `game_vars_tool` (the filling of the game's variables, on a made-up example), `res_log` and on Linux `crash_report`
   (the tools for finding a fault), `retrace_clock` (the clock that gives the match in its window the N64's speed),
   `frame_chain` (one picture from the several lists of drawing commands of a frame), `frame_blend` (the pictures
   between the game's frames for 60 a second, on made-up frames), `frame_capture` (the capture of a frame's lists, on
   made-up ones), `n64_compare` (the tool that compares a match with the original game, on made-up files), `console_log`
   (the player's console log in each of this system's ways of copying the output into it, and a crash report in it even
   while the console holds its writers back), `restart` (Reset's new start: the same command line, and its exit code
   passed on), `man_records` and `man_events` (the Match Inspector's reader of the game's men, and what the Player
   Console hears of them, on made-up records), `graphics_settings` (the graphics settings' values in the settings file),
   `sound_backend` (the tests' silence: with `SDL_AUDIO_DRIVER` set, LibUltraShip's SDL player) and `pad_ports` (the
   game pads on the controller ports, with SDL's virtual pads), with a test for each mistake that these must report
   (those that open a window are skipped where none can open), `dev_match_no_name` (an option without its file name is
   reported) and `dev_match_not_built` (the program says that this build has no match). `rom_check` needs your ROM; CI
   must never have one, so CTest lists it as skipped.
6. *Check hello's picture*: in `build/debug`, `xvfb-run ./hello --check --frames 30`. hello draws 30 frames; after the
   third it reads the picture back and checks the white markers in its corners, the shapes placed with
   `gSPForceMatrix` and `gSPModifyVertex`, and the colours of eight squares: textures read through IA16 and RGBA16
   palettes, and textures tagged IA4 and IA8 drawn with palettes on and off (the comment at the top of
   `hello/main.cpp` describes the picture). The runner has no sound card, so SDL's `dummy` sound driver is used.

**Linux (GCC), with the game's code**, on Ubuntu 24.04: what a release builds, without the ROM.

1. *Get the code, with the LibUltraShip submodule*, into the folder `final-mutiny`.
2. *Get the decompilation (branch port-groundwork) beside it*, into the folder `source`, where CMake looks for it
   ([GAME_CODE.md](GAME_CODE.md)). wwf-no-mercy is a public repository, so this needs no key.
3. *Install the tools and libraries*: the same list as the first job, without the virtual screen.
4. *Configure (preset "debug"), and check that it compiles the whole game*: configure prints
   `Game code: compiled from ...`, then, since a clone of the decompilation has no data from the ROM, that the lists of
   game files are the decompilation's kept ones (`port/game_files_match.txt` and `port/game_files_boot.txt`, below),
   and at last `Game code: final-mutiny is the player's program, with the whole game (N game files)`. The step fails
   when that last line is missing.
5. *Build*: `final-mutiny`, the whole game, and `final-mutiny-match`, the developer match, among the rest.
6. *Run the tests*: every test that needs no ROM, those of the first job and those that need game code but no ROM, such
   as `draw_switches`; the tests that need the ROM are listed as skipped.

**The decompilation's kept lists.** The game files a program compiles are worked out by the decompilation's
`tools/port_filelist.py`, from data that the decompilation's own build extracts from the ROM. A clone has no such data,
so the decompilation also keeps the lists it last worked out, and the call check's tables of function addresses
(`port/call_tables_boot.txt`); its `docs/port.md` ("The kept lists, for a machine with no ROM") says when to write them
again. Where the tool can run (your computer, with the ROM), configure compiles what the tool works out now and warns
when a kept list differs, and the tests `game_files_kept_match` and `game_files_kept_boot` fail then: a list out of
date would make CI and the releases build another program. Write the list again and commit it in the decompilation
before pushing.

**Windows (clang-cl)**, on Windows Server 2022 with Visual Studio 2022:

1. *Get the code, with the LibUltraShip submodule*.
2. *Restore the libraries vcpkg built in earlier runs*: on Windows, LibUltraShip gets SDL3, GLEW, zlib, bzip2, libzip,
   nlohmann-json, tinyxml2 and spdlog through vcpkg, which builds them from source and keeps a zip of each. This step
   brings back the zips saved by an earlier run, so vcpkg can skip those builds.
3. *Set up Visual Studio's tools for 64-bit Windows*: what the "x64 Native Tools Command Prompt for VS 2022" does. It
   puts Visual Studio's libraries and linker on the path, which clang-cl uses.
4. *Show which clang-cl compiles the port*: its path and version, for the record.
5. *Configure (preset "windows-relwithdebinfo")*: LibUltraShip's CMake downloads vcpkg into `build/_vcpkg` and has it
   build (or unzip) the libraries, as static libraries (`x64-windows-static`), then everything else happens as on Linux.
6. *Save the libraries vcpkg built*: stores the zips for the next run, even if a later step fails.
7. *Build*, 8. *Run the tests*, 9. *Check hello's picture*: as on Linux; the tests also have `windows_subsystem`
   (every program a console program, so that a double-click opens the console window beside the game). On Windows,
   hello draws with Direct3D 11 (Windows' software renderer): the runner has no OpenGL driver, and a program on
   Windows draws with OpenGL unless its settings file names another backend, so the step first writes
   `hello.cfg.json` naming DirectX 11.
10. *Check that hello draws with DirectX 11 where OpenGL is missing*: the same check without that settings file. hello
   must find that the runner has no OpenGL, say so, draw the same picture with Direct3D 11, and leave OpenGL in the
   settings file it writes.
11. *Show LibUltraShip's log*, only when a step failed. On Windows, LibUltraShip writes its messages to
   `logs/hello.log` beside hello rather than to the step's output, so this step prints that file.

**Windows (clang-cl), with the game's code**, on Windows Server 2022: what a release builds for Windows, without the
ROM. Its steps are the Windows job's 1 to 8, with the decompilation's `port-groundwork` branch beside the code in
`source`, as in "Linux (GCC), with the game's code": configure must print
`Game code: final-mutiny is the player's program, with the whole game (N game files)`, the build compiles the game's C
with clang-cl, and the tests that need no ROM run. It restores vcpkg's zips but leaves saving them to the other job.
A few tests are left out on Windows, where what they look at does not exist: `game_vars` and its controls (they read
the program's symbols with nm, and a Windows program keeps them in its .pdb), `dev_match_pipe` and
`dev_match_keeps_files` (a shell, `/dev/stdin`, symbolic links and POSIX file rights), `dev_match_window_no_screen`
(`SDL_VIDEO_DRIVER=none` does not stop the DirectX 11 window), the gdb tests, and the Linux-only ones that Linux CI
runs anyway (the crash report's functions, `first_launch`, one core, closing by a signal).

**Why clang-cl.** clang-cl is Clang with Visual Studio's options, libraries and linker, and it comes with Visual Studio
as the "C++ Clang Compiler for Windows". The game's C, compiled from the decompilation, needs GNU C and Clang's
options, which Visual Studio's own compiler (cl) does not take; clang-cl takes them when each has `/clang:` before it,
so `fm_game_code()` in `CMakeLists.txt` gives the game's C the same settings on Windows as on Linux. CMake uses one
compiler family per build, so clang-cl compiles everything, LibUltraShip and the port's C++ too, and CI builds what a
release will build. With Visual Studio's own cl, configure leaves the game's code out and says so.

**Why RelWithDebInfo.** It is what a release builds. (In a Debug build LibUltraShip moved a program's output to a
console window of its own, where CI would not see what hello prints; patch 0015 keeps a console program's output where
it was.) Some of LibUltraShip's errors on Windows open a message box; on CI nobody can close it, so such a run ends at
the step's time limit.

## Running the same steps on your own computer

**Linux or WSL**, from the repository folder (the first line only once, in a fresh clone):

```
git submodule update --init
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
cd build/debug && ./hello --check --frames 30
```

Under WSL, hello's window opens on your desktop, so no virtual screen is needed. With your ROM in the decompilation's
folder next to the repository, `ctest` also runs `rom_check` on it, and with game code the tests CI never builds:
`rom_loader`, `game_vars`, `res_convert`, `game_sdk_frame`, `dev_match` and the asset viewer's checks, whose window
opens on your desktop too. To build exactly what CI builds, with no ROM, point `FM_DECOMP_DIR` at a folder that does
not exist, in a build folder of its own. From the repository folder:

```
cmake -S . -B build/no-rom -G Ninja -DCMAKE_BUILD_TYPE=Debug -DFM_DECOMP_DIR=/nonexistent
cmake --build build/no-rom
ctest --test-dir build/no-rom
```

To draw on the CPU as CI's Linux runner does, with no sound device, start hello as
`GALLIUM_DRIVER=llvmpipe SDL_AUDIO_DRIVER=dummy ./hello --check --frames 30`.

**Windows**: install Visual Studio 2026 or 2022 with the "Desktop development with C++" workload and, among that workload's
optional parts, "C++ Clang Compiler for Windows" (that is clang-cl); Git for Windows; and Python 3, for builds with the
game's code. A Windows build needs its own clone on the Windows side: a copy inside WSL cannot be built from Windows.
Open Visual Studio's "x64 Native Tools Command Prompt" (Start menu, Visual Studio's folder; it sets up the 64-bit
tools, which the "Developer PowerShell" does not) and run:

```
git clone --recursive https://github.com/soulsdweeb212/final-mutiny.git C:\src\final-mutiny
cd C:\src\final-mutiny
cmake --preset windows-relwithdebinfo
cmake --build --preset windows-relwithdebinfo
ctest --preset windows-relwithdebinfo
cd build\windows-relwithdebinfo && hello.exe --check --frames 30
```

The first configure downloads vcpkg into `build\_vcpkg` and builds the libraries, which takes a few minutes. Deleting
the `build` folder deletes them too. On a PC that has OpenGL, hello draws with it; CI's runner has none, so there it
draws with DirectX 11. This builds what the first Windows job builds, without the game's code. For the whole game, as
the second job and the releases build it, clone the decompilation beside the repository first
(`git clone --branch port-groundwork https://github.com/soulsdweeb212/wwf-no-mercy.git C:\src\source`), and set
`FM_ROM` to your ROM's path (`set FM_ROM=C:\path\to\your.z64`) to run the tests that need it too. The README's
"Building on Windows" does the same in Visual Studio.

## Adding to CI, or setting it up from nothing

**Adding a test.** `ci.yml` does not change. Tests are listed in `CMakeLists.txt`, inside `if(BUILD_TESTING)` blocks,
with `add_test`, and `ctest` runs every test listed there, on your computer and on both runners. For example, the
`rom_missing` test is:

```cmake
add_test(NAME rom_missing COMMAND final-mutiny ${CMAKE_BINARY_DIR}/no-rom-here.z64 --headless)
set_tests_properties(rom_missing PROPERTIES PASS_REGULAR_EXPRESSION "no-rom-here\\.z64: file not found")
```

A test passes when its program ends with exit code 0, or, as here, when its output contains the given text. Either
way it fails when its output holds a report of AddressSanitizer, LeakSanitizer or UndefinedBehaviorSanitizer (an
`asan` build): the last lines of `CMakeLists.txt` set that for every test in the file, so a new test goes above them.
A test that runs on CI must not need the ROM: a test that does ends with code 77 when it finds none, and is given
`SKIP_RETURN_CODE 77`, as `rom_check` is, so that CTest lists it as skipped.

**Adding a step.** Add an entry under a job's `steps:`, indented exactly like the others:

```yaml
      - name: Show the compiler's version
        run: gcc --version
```

`name:` is what GitHub shows, and `run:` is the command. Steps run in the order they appear. On Linux, several
commands can share a step: write `run: |` and put each command on its own line below it, indented further (the install
step in `ci.yml` does this); bash stops at the first one that fails. On Windows, PowerShell does not stop at a command
that fails, so give each command its own step, or check its exit code as the fallback step in `ci.yml` does (see "Pass
or fail").

**Adding another system** (macOS, for example). Copy a whole job, from its key (such as `linux:`) to the end of its
steps, give it a new key and `name:`, and set `runs-on:` to that system's runner (for example `macos-15`). Then change
the steps that differ:

- how the tools are installed (Homebrew's `brew install` on macOS instead of `apt-get`);
- every step that names a preset: add a configure, a build and a test preset with the same name to
  `CMakePresets.json`, limited to that system by a `condition` like the existing ones;
- "Check hello's picture": `xvfb-run` and the Mesa packages exist only on the Linux runner, so start hello directly
  and put `timeout-minutes:` on the step instead of the `timeout` command. Whether hello can draw and pass `--check` on
  a new system has to be tried there first.

**Trying changes on a branch.** CI runs on every branch, so changes to `ci.yml` can be tried on a branch of their own
and merged into `main` once that branch's run is green:

```
git checkout -b ci-change
git add .github/workflows/ci.yml
git commit -m "Say what the change does"
git push -u origin ci-change
```

**Setting it up from nothing**, in a new repository:

1. In the repository folder, create the folder `.github/workflows` and, inside it, a file whose name ends in `.yml`,
   for example `ci.yml`. A copy of this project's file is a good start.
2. The smallest recipe that works looks like this:

   ```yaml
   name: CI
   on:
     push:
   jobs:
     build:
       runs-on: ubuntu-24.04
       steps:
         - uses: actions/checkout@v7
         - run: echo "The code is here and the runner works."
   ```

3. Commit the file and push it. The run appears on the repository's Actions tab. (Actions must be allowed in the
   repository's Settings, under Actions, then General; they are by default.)
4. Add steps one at a time, pushing after each change, until the recipe builds and tests everything.
5. Add the badge to the README, with `OWNER/REPOSITORY` replaced (for this project, `soulsdweeb212/final-mutiny`):

   ```
   [![CI](https://github.com/OWNER/REPOSITORY/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/OWNER/REPOSITORY/actions/workflows/ci.yml)
   ```

## Releases

A release is what a player downloads from the repository's Releases page: the player's program, `final-mutiny`, built
with the whole game's code, in one Linux file (an AppImage) that also runs on a Steam Deck and in a zip for Windows,
and nothing of the game's data. The player brings their own ROM; on its first launch the program writes the game's
archive `nomercy.o2r` from it ([GAME_CODE.md](GAME_CODE.md)), and from then on runs from that.

The recipe is [.github/workflows/release.yml](../.github/workflows/release.yml). It runs when a tag whose name starts
with `v` is pushed. First, on a Linux runner of its own, it runs the call check over the game files `final-mutiny`
compiles (the decompilation's `tools/port_calls.py`, its `docs/port.md` says how it works): a call that would crash or
pass a wrong value on a PC, and that the decompilation's `port/calls_allow.txt` does not list, stops the release
before the AppImage or the zip is made. The runner has no ROM, so the checker reads the tables of function addresses
in the game's data from the decompilation's `port/call_tables_boot.txt`. Then, on another Linux runner, it:

1. gets this repository and, beside it in `source`, the decompilation's `port-groundwork` branch, as CI's
   "Linux (GCC), with the game's code" does;
2. checks that the tag is the program's version: tag `v0.0.1` needs `VERSION 0.0.1` in `CMakeLists.txt`;
3. configures with the `relwithdebinfo` preset and stops if the whole game's code was left out (the line
   `Game code: final-mutiny is the player's program, with the whole game` is missing). There is no ROM on the runner,
   so the lists of game files are the decompilation's kept ones;
4. builds, runs the tests (those that need the ROM are skipped), and starts the program once with no ROM, which must
   say "No ROM found" and end with code 1;
5. packs the program into an AppImage (`tools/make_appimage.sh`, below) and writes its SHA-256 checksum;
6. creates the release, marked as a pre-release, with the AppImage, the Windows zip, their checksums and notes that
   say how to use them on Windows, on Linux and on a Steam Deck and which commits of both repositories they were built
   from. This step waits for the Windows job below; a release is published only with both files.

At the same time, on a Windows runner, the job "Windows zip":

1. gets both repositories as above, and vcpkg's zips as CI's Windows jobs do;
2. configures with the `windows-relwithdebinfo` preset (clang-cl) and stops if the whole game's code was left out;
3. builds, runs the tests, and starts `final-mutiny.exe --headless --frames 10` once with no ROM, which must say
   "No ROM found" and end with code 1;
4. packs `FinalMutiny-<tag>-windows-x64.zip` (below), checks that it holds exactly its five files, and writes its
   SHA-256 checksum;
5. keeps the zip with the run, and `final-mutiny.pdb` beside it, as a separate artifact that is never published.

"Run workflow" on the Actions tab (choose "Release" on the left) runs everything but the last step of the Linux job and
keeps the AppImage, the zip and the .pdb with the run (under Artifacts) without publishing anything, which is how to
try the recipe before a real release.

**To make a release:** set the new version in `CMakeLists.txt` (`project(final-mutiny VERSION ...)`), commit and push
it, then tag that commit and push the tag:

```
git tag v0.0.2
git push origin v0.0.2
```

The release is built from the newest commit of the decompilation's `port-groundwork` branch at that moment, so push
the decompilation first, with its kept lists up to date.

**What is in the AppImage.** `tools/make_appimage.sh BUILD_DIR OUTPUT` copies `final-mutiny` (without its debug
information), `f3d.o2r` (LibUltraShip's shaders, which hold no game data) and the game pad list `gamecontrollerdb.txt`
with its licence into a folder laid out as a small Linux system, and runs linuxdeploy, a tool that copies in the
libraries the program needs that a system may lack (libzip, tinyxml2, spdlog, fmt, bzip2 and OpenSSL's libcrypto) and
packs the folder into one file. The script downloads linuxdeploy once, at a fixed version, into `tools/.cache`. Beside
the program goes `THIRD-PARTY-NOTICES.txt` (`tools/third_party_notices.py`), which says:

- under which terms the release is passed on. Final Mutiny's own code is under the MIT licence, but the program also
  holds the game's code, compiled from the decompilation, which is under the GNU General Public License version 3. So
  the program as a whole is distributed under the GPL-3.0's terms, and the file gives that licence's text;
- where its whole source is: the two repositories, at the commits it was built from. The script stops when either
  folder has changes that are not in its commit, since the file would then name the wrong source;
- the licence of every library built into the program (SDL3, ImGui, LibUltraShip and the libraries it fetches, the
  fonts they embed) or carried in the AppImage (each with its Debian package's copyright file). On Windows the
  libraries vcpkg built are all linked into the program, and each comes with the copyright file vcpkg installs beside
  it. A notice it cannot find stops the script, so no release goes out without one.

The AppImage holds no game data: list its files with `./FinalMutiny-....AppImage --appimage-extract` (it writes them
into `squashfs-root`).

**Where the program keeps its files.** The AppImage's launcher, `packaging/AppRun`, decides it: an AppImage runs from
a read-only folder, so it sets `$SHIP_HOME` to the folder that holds the AppImage when that can be written to (the
player puts the ROM there too), or else to `~/.local/share/final-mutiny`. The archive, the save
(`final-mutiny.flash`), the settings and the logs go there, so they stay when a newer AppImage replaces the old one in
the same folder; nothing goes into the current folder, which Steam chooses. The program itself follows the same rule
when it is started without the launcher (`src/first_launch.cpp`), and tells the player when the files went to
`~/.local/share/final-mutiny`. Wherever the files go, the program looks for the ROM in their folder, beside the
AppImage (the folder of `$APPIMAGE`, which the AppImage's runtime sets) and in the current folder, in that order, and
takes the first whose SHA-1 is the supported ROM's. `packaging/` also holds the desktop entry and the icon, a picture of
the port's own (`packaging/make_icon.py` draws it; the game's pictures are never used).

**Which Linux it runs on.** The release is built on Ubuntu 24.04, so the AppImage needs glibc 2.39 or newer: SteamOS
3.7 and later (the Steam Deck; SteamOS 3.8, stable since June 2026, has glibc 2.41), Ubuntu 24.04, Fedora 40, Debian 13,
Arch and later. (The program and its libraries ask for GLIBC_2.38 and GLIBCXX_3.4.32 at most; the runner's 2.39 is the
safe statement.) Do not move the release to a newer runner without checking the Steam Deck's glibc first: Ubuntu
26.04 has 2.43, which the Deck cannot start. linuxdeploy packs AppImage's static runtime, which needs no libfuse.so.2,
only a `fusermount` or `fusermount3` program (SteamOS has one for its Flatpak apps); where FUSE is missing,
`APPIMAGE_EXTRACT_AND_RUN=1` runs the AppImage by unpacking it first.

**What is in the Windows zip.** One folder, `FinalMutiny-<tag>-windows-x64`, with five files: `final-mutiny.exe`,
`f3d.o2r`, `gamecontrollerdb.txt` with its licence `gamecontrollerdb.LICENSE.txt`, and `THIRD-PARTY-NOTICES.txt`
(as above, from the Windows build). Everything the program needs is linked into the .exe, Visual Studio's C and C++
libraries too, so a player installs nothing first. It holds no game data; the release step fails if the zip holds any
other file. On Windows the program keeps its files in its own folder, always (LibUltraShip's rule there; `$SHIP_HOME`
is not read): the player's ROM goes there, and the archive, the save, the settings and the logs are written there, so
the folder must be one the player can write to, not Program Files; when it is not, the program says so and stops. The
program is a console program: started by a double-click, it opens a console window beside the game's window, with its
messages, which also go to `logs/final-mutiny.log` in its folder, and a problem before the game starts (no ROM, the
wrong ROM) is also shown in a message box. The .exe is not signed, so Windows SmartScreen may warn about an unknown
publisher.

**The debug symbols.** `final-mutiny.pdb` (kept with the run, not published) names the functions and source lines of
that one build. With it, an address from a crash report of a released .exe turns into a line of code
([GAME_CODE.md](GAME_CODE.md), "Finding a fault in a match", says how).

## Keeping CI working

- The list of `apt` packages is in four places, README.md, ci.yml's two Linux jobs and release.yml. Change them
  together.
- The machines are named in ci.yml (`ubuntu-24.04`, `windows-2022`). GitHub retires old ones after a few years; then
  the name is changed to a newer one (for example `windows-2025`).
- The actions CI uses have versions in ci.yml (`actions/checkout@v7`, `actions/cache/...@v6`,
  `ilammy/msvc-dev-cmd@v1`), raised when GitHub marks one as outdated.
- LibUltraShip's CMake fetches vcpkg on the first Windows configure, at the commit patch 0014 pins (README.md,
  "LibUltraShip and its patches"), so the library versions on Windows change only with that commit, while Linux builds
  the SDL3 3.4.12 pinned in `cmake/libultraship.cmake`.
- The saved vcpkg zips are listed under Actions, then Caches. Deleting them is safe: the next run builds the libraries
  again.
