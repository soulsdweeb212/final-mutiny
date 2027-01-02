# Final Mutiny

[![CI](https://github.com/soulsdweeb212/final-mutiny/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/soulsdweeb212/final-mutiny/actions/workflows/ci.yml)

Final Mutiny is a native PC port of No Mercy (Nintendo 64) for Linux and Windows, built on
[LibUltraShip](https://github.com/Kenix3/libultraship) from the game's decompiled C source.

It is not an emulator. An emulator pretends to be the Nintendo 64 and runs the cartridge's machine code. Final Mutiny
takes the game's own C code from the decompilation ([wwf-no-mercy](https://github.com/soulsdweeb212/wwf-no-mercy)),
compiles it for the PC, and runs it there directly.

**Status:** the whole game runs from a natural boot, with its sound and saves, in a window at the N64's speed. On its
first start `final-mutiny` writes the game's archive from your ROM, and from then on starts from the archive. Three
more programs: the developer program `final-mutiny-match` plays matches without the menus, a test program, `hello`,
draws a test picture, and the asset viewer, `viewer`, draws a model, an effect sprite and a picture from your ROM with
the game's own code.

## No game data included

This repository contains no ROM data, graphics, models, sounds or music from the game, and it never will. To use it
you must supply your own legally obtained copy of the game's ROM; on its first start the port writes the game's archive
(`nomercy.o2r`) from it, on your machine. Do not open issues or pull requests that contain game data.

Final Mutiny is a fan project. It is not affiliated with or endorsed by THQ, AKI Corporation, Nintendo, WWE or any
other rights holder of the game. All trademarks belong to their owners.

## Playing on Windows, Linux or a Steam Deck

Releases are on the repository's [Releases page](https://github.com/soulsdweeb212/final-mutiny/releases), two files:
`FinalMutiny-vX.Y.Z-windows-x64.zip` for 64-bit Windows 10 or newer, and `FinalMutiny-vX.Y.Z-x86_64.AppImage` for Linux
systems with glibc 2.39 or newer (SteamOS 3.7 and later, Ubuntu 24.04, Fedora 40, Debian 13, Arch).

**Windows:** unpack the zip into a folder of its own, one you can write to (not Program Files), put your ROM (any name
ending in `.z64`, `.n64` or `.v64`) in that folder, and start `final-mutiny.exe`; nothing else needs installing. The
first start writes the game's archive, `nomercy.o2r`, from the ROM into that folder; keep the ROM there, as a newer
version may need it to write the archive again. The save (`final-mutiny.flash`), the settings and the logs are kept in
the same folder, so keep them when you unpack a newer version there. A console window opens beside the game with its
messages, and what it shows also goes to `logs/final-mutiny.log` in that folder (the last run's log is kept as
`logs/final-mutiny-previous.log`, and those of the eight runs before it with a number), the file to look at, or send,
when something goes wrong. The program is not signed, so Windows may warn that its publisher is unknown: "More info",
then "Run anyway".

**Linux:** put the AppImage and your ROM (any name ending in `.z64`, `.n64` or `.v64`) in a folder of their own, make
the AppImage executable (`chmod +x FinalMutiny-*.AppImage`) and start it. The first start writes the game's archive,
`nomercy.o2r`, from the ROM into that folder; keep the ROM there, as a newer version may need it to write the archive
again. The save (`final-mutiny.flash`), the settings and the logs are kept in the same folder, so keep them when you
put a newer AppImage there. If the folder cannot be written to, they go in `~/.local/share/final-mutiny`, and the
program says so; it still finds the ROM beside the AppImage.

**Steam Deck:** do the same in Desktop Mode (for example in `~/Games/FinalMutiny`; Properties, Permissions, "Is
executable" makes the AppImage executable), then add the AppImage to Steam with "Add a Non-Steam Game", without a
compatibility tool. In Game Mode the game fills the screen (4:3, black bars at the sides), the Deck's own controls play
controller 1 with no keyboard, and the Steam button's "Exit game" quits and keeps the save.

[docs/CI.md](docs/CI.md#releases) says what is in a release and how one is made.

## The supported ROM

Only one version of the game is supported: the North American release, 32 MiB, with the SHA-1 checksum
`91cee3d096f4a76644d8b35b9aead6448909abd1`. To see your file's checksum, run `sha1sum yourgame.z64`.

ROM dumps come in three byte orders, usually named `.z64`, `.n64` and `.v64`. The program accepts all three: it turns
the file into `.z64` order in memory, then checks the checksum.

## Building (Linux, or WSL on Windows)

These steps build in Linux. To build natively on Windows, with Visual Studio 2026 or 2022, see
[Building on Windows](#building-on-windows-visual-studio) below.

These steps were written on Ubuntu 24.04. The first build needs an internet connection: it downloads SDL3 and a few
small libraries that LibUltraShip uses, at fixed versions.

### Step 1: install the tools

```
sudo apt update
sudo apt install git build-essential gdb cmake ninja-build pkg-config libpng-dev libglew-dev libgl-dev libegl-dev \
    libgles-dev libzip-dev zipcmp zipmerge ziptool nlohmann-json3-dev libtinyxml2-dev libspdlog-dev libx11-dev \
    libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
    libwayland-dev libdecor-0-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev
```

This installs git, the C and C++ compiler (GCC), the build tools (CMake and Ninja), the debugger (gdb), and the
libraries LibUltraShip uses for its window, graphics, sound and game pads.

### Step 2: get the code

The port is built from two repositories, side by side in one folder:

- **final-mutiny** (this repository): the port. It brings in LibUltraShip as a *git submodule*, a repository inside
  this one, in `lib/libultraship`.
- **source**: the decompilation, the game's own C code, on its `port-groundwork` branch, which has the game's PC code.
  The build compiles the game's C straight from this folder ([docs/GAME_CODE.md](docs/GAME_CODE.md)), and looks there
  for your ROM.

```
mkdir no-mercy-port
cd no-mercy-port
git clone --recursive https://github.com/soulsdweeb212/final-mutiny.git
git clone -b port-groundwork https://github.com/soulsdweeb212/wwf-no-mercy.git source
```

`--recursive` downloads the submodule as well. If you cloned without it, run `git submodule update --init` in the
`final-mutiny` folder.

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

The first command, *configure*, sets up the build folder `build/debug`, says whether it found your ROM, and says
whether it compiles the game's code: `Game code: compiled from ...`, or `Game code: not built` with the reason
([docs/GAME_CODE.md](docs/GAME_CODE.md) lists them). On its
first run it downloads the libraries and applies the port's fixes to LibUltraShip (see
[LibUltraShip and its patches](#libultraship-and-its-patches)); after that it works offline. The second command
compiles everything; the first time, that includes LibUltraShip and SDL3, which takes a few minutes. The third runs
the tests:

| Test | What it checks | Needs the ROM |
| :-- | :-- | :-- |
| `sha1` | The checksum code gives the known answers for four standard inputs. | no |
| `rom_order` | A made-up image is recognised in all three byte orders with the same checksum, and is refused because it is not the game. A wrong first word, a too-small file and one changed byte are caught. | no |
| `rom_check` | Your ROM is accepted. Copies of it in `.n64` and `.v64` order, made in memory, are accepted with the same checksum. A copy with one changed byte is refused. No copy is ever written to disk. | yes; listed as skipped without it |
| `game_sdk`, `game_sdk_...` | The port's versions of the Nintendo and sound functions: messages, threads, retraces, controllers, the Rumble Pak, and the music player's songs and effects with their fades, the Sound Player's hold on the songs, and the news of the animations that the game starts. Each `game_sdk_...` test plants one mistake, which must be reported. | no |
| `sound_bank`, `sound_synth`, `sound_test_voice`, each with `..._...` | The game's three sound banks, every sample decoded; the synthesizer that plays them; and the Sound Test's voice on it: each sample starts at the pitch it was recorded at, and nothing is sent while nothing changes. The sound goes into memory, never to a sound device. Planted mistakes must be reported. | yes; listed as skipped without it |
| `slots`, `slots_...` | The table of handles, the 4-byte numbers that stand for addresses in some of the game's records. Four wrong uses must stop the program. | no |
| `game_heap`, `game_heap_...` | The memory that the port gives the game: new blocks hold zeros, and the game's drawing may read a little past a block, as on the N64. In the asan build, any other read there must be reported, and planted mistakes must be found. | no |
| `game_vars_fill`, `game_vars_fill_...`, `game_vars_tool` | How the game's variables are defined and filled, on a small made-up example. Each planted mistake must be reported. | no |
| `rom_missing` | The program, started with a ROM path that does not exist, says "file not found". | no |
| `first_launch` | Only with game code. The player's launch, in a folder of its own: with no ROM anywhere it says where to put one; the first start with the ROM writes the game's archive and boots the game from it; the next start, without the ROM, boots from the archive; an archive with one byte damaged, one cut short, one of another format and one from another ROM are written again; in a folder it cannot write to the game runs from the ROM and the program says why; a ROM that is not the supported one is refused; in its window the game keeps its save file, log and settings in its folder, and its console log holds what it printed and LibUltraShip's lines, starting with the version and folder lines printed before it opened; a log level of the settings file leaves LibUltraShip's lines out of it; and started as the AppImage from a folder it cannot write to, it finds the ROM beside the AppImage ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-players-launch)). | yes; listed as skipped without it |
| `console_log`, `console_log_no-copy`, `console_log_console-first`, `console_log_one-previous`, `console_log_log-held` | The player's console log copies what the program prints into `logs/final-mutiny.log`, in each way it has on this system (Linux's tee; Windows' copy beside its console window, and its file for a program without a console), while the terminal, console or pipe still gets it; a pipe or file on Windows is left alone. The lines printed before the log opened come right after its header. The logs of the last ten starts are kept (`logs/final-mutiny-previous.log` is the one before, then `-previous-2` to `-previous-9`), and a crash report comes after every line printed before it, in the files even while the console holds its writers back. On Windows a program without any output leaves no handle to its log open. The controls open each way as file only, plant the old order of a crash report (the console before the files), keep one older log, and (Windows only) leave a handle to the log open; each must be reported. | no |
| `restart`, `restart_no-restart`, `restart_unquoted` | Reset's new start (`src/restart.c`), with a small program of its own: it gets the same command line, with spaces, quotes and letters outside ASCII, and its exit code is the one that the first start's caller sees. The controls start nothing, and (Windows only) start the program as Turnbuckle Dive does, which takes an argument with a space apart; both must be reported. | no |
| `windows_subsystem`, `windows_subsystem_wrong`, `windows_subsystem_planted-gui` | Windows only. `final-mutiny.exe` and the developer programs are console programs in their PE headers, in every build, so a double-click on `final-mutiny.exe` opens its console window beside the game. The controls expect a GUI `final-mutiny.exe`, and check a copy of it made a GUI program; both must be reported. | no |
| `sound_backend`, `sound_backend_...` | With `SDL_AUDIO_DRIVER` set, as the tests set it (`dummy`) to stay silent, the sound goes through LibUltraShip's SDL player, on Windows too, where LibUltraShip would otherwise play through WASAPI; and the settings file keeps the player it named. Opens a window out of sight, and is listed as skipped where none can open. Planted mistakes must be reported. | no |
| `graphics_settings`, `graphics_settings_...` | The graphics settings of F1, Settings, Graphics: values someone edited by hand in the settings file are brought to the nearest choice before the window starts; the tests' runs start with the starting values and leave the file as it was; no file of `src` turns on LibUltraShip's controller navigation, so no game pad button opens the F1 menu bar (View plays Z); the names are LibUltraShip's. The `window` ones open a window out of sight and check what it draws with, and are listed as skipped where none can open. Planted mistakes must be reported. | no |
| `frame_blend`, `frame_blend_...` | The pictures between the game's frames for 60 a second, on frames the test makes: each 3D thing halfway between its two places, turned the shorter way round, a wrestler's parts on the body; what jumped, turned round or took another pose drawn as the frame has it; nothing blended over a camera cut, after another overlay loaded or for the first frame; 60 only on a screen of 59 pictures a second or more, and not for a while on a computer that cannot draw it. Planted mistakes must be reported. | no |
| `pad_ports`, `pad_ports_...` | The game pads and the keyboard on the four controllers, with SDL's virtual pads, so no real pad is needed: each pad gets a controller of its own; every key and pad button of the default layouts gives the game its button; a settings file of an older build gets these defaults once, and the user's own changes after that are kept; each controller's rumble reaches its own pad, and the game's Rumble Pak starts and stops it. The `window` ones open a window out of sight and are listed as skipped where none can open. Planted mistakes must be reported. | no |
| `opengl_check` | How the program finds out whether OpenGL can draw: OpenGL versions from 3.0 up are accepted and older ones refused with the reason, and SDL's dummy screen, which has no OpenGL, gives a reason too. | no |
| `rom_loader` | Only with game code. The game's own loader loads all 19458 resources of your ROM, and they equal what a second, separate reader finds (one checksum over them all); also from `.n64` and `.v64` copies made in memory. The game's heap gives back every block it takes. | yes; listed as skipped without it |
| `rom_loader_detects_change` | Only with game code. `rom_loader` with one byte of a resource changed after loading must fail on the checksum. | yes |
| `splash_faces`, `splash_faces_shifted`, `splash_faces_centred` | Only with game code. The splash screen's five cube faces made from Kane's masks in your ROM: each mask stretched edge to edge across its face, the greys as in the ROM, the reds turned to blue, green and purple (or kept on the red side and the top), a dark tint of the side's colour where the mask is transparent, every texel opaque, and the game's resource tables and heap left as they were. The controls expect other hues, and the old layout with the mask unstretched in the middle; both must fail. | yes; listed as skipped without it |
| `roster`, `roster_shifted`, `roster_entrant-zero`, `roster_rom-first` | Only with game code. The names and entrance songs of the game's wrestlers, read from your ROM, have the checksums that a second, separate reader gave (the repository has none of the names); created and renamed wrestlers are found where the menus or a match keep them; and reading them leaves the game's heap and the log of its resources as they were. Names read from a wrong place, the game's own search, which answers the first wrestler for one it does not find, and the ROM's name for a renamed wrestler must be reported. | yes; listed as skipped without it |
| `game_vars`, `game_vars_...` | Only with game code. All the game's variables that a match uses, filled from your ROM, equal what a second, separate reader works out; and loading the match's part again gives them their first values again. Planted mistakes must be reported. | yes; listed as skipped without it |
| `res_convert`, `res_convert_fault_...` | Only with game code. Every resource that a match, the developer boot, the menus or create-a-wrestler load has its numbers in the PC's byte order, and the game's functions read from it what the N64's own instructions read. Planted mistakes (in the sheets, pictures, frames, lists, menu backdrops and create-a-wrestler's tables too) must be reported. | yes; listed as skipped without it |
| `game_sdk_frame`, `game_sdk_frame_...` | Only with game code. The game's own render thread, animation reader, songs, controller code and Rumble Pak motor code run on the port's Nintendo functions. Planted mistakes must be reported. | yes; listed as skipped without it |
| `save_order`, `save_order_unturned-...` | Only with game code. The flash save's bytes are the N64's: the game's own save code, on the port's flash chip, writes its header and chunk pages with every number big-endian and the N64's checksums, reads its save back, and keeps the run's block of the save image big-endian; each value is worked out from the game's assembly. Planted pages and rows in the PC's order must be reported. | yes; listed as skipped without it |
| `res_log`, `res_log_...`, `crash_report_...`, `gdb_man...`, `planted_read...` | The tools for finding a fault: the list of loaded resources, the report after a crash, gdb's line for a wrestler, and in the asan build a planted mistake in the game's code. The last two only with game code. | no |
| `dev_match`, `dev_match_kinds`, `dev_match_restart` | Only with game code. A whole match of two computer players, a short match of each kind, and one that the pause menu starts again run without a window and pass their own checks ([docs/GAME_CODE.md](docs/GAME_CODE.md#a-match-without-a-window)). | yes; listed as skipped without it |
| `dev_match_log...`, `dev_match_repeatable`, `dev_match_second_match`, `dev_match_detects_...` | Only with game code. The same match twice gives the same log, frame by frame, and each of the checks finds a mistake made for it. | yes; listed as skipped without it |
| `pads_...` | Only with game code. Players and their pads: a match played by the pad bot to its decision, recorded and replayed to the same log; a pad file of plain inputs with one byte changed changes the log from that frame on; a second match from the same seed goes as the first; pad scripts pause the match and start it again; `--players` gives the game its players ([docs/GAME_CODE.md](docs/GAME_CODE.md#pad-files-and-pad-scripts)). | yes; listed as skipped without it, except those that check the command |
| `dev_match_pipe`, `dev_match_keeps_files`, `dev_match_no_name` | Only with game code, except the last one. The matches can come through a pipe, and an option that writes a log leaves every file alone that is not an older log of its own, also after a mistake in the command. | yes, except the last one; listed as skipped without it |
| `dev_match_draw_...`, `dev_match_hide_...` | Only with game code. With a draw group, the HUD or everything hidden, a match hides just that in every frame and goes as without it ([docs/GAME_CODE.md](docs/GAME_CODE.md#draw-groups)). | yes; listed as skipped without it |
| `dev_match_window_...` | Only with game code. The match in its window, drawn out of sight: the same match as without one, at the N64's speed, on all processor cores; closing, holding and capturing it; the Match Inspector's pause and slow motion, and the same match with it or the Player Console showing; the Player Console's log of the men's animations against their records; at 60 pictures a second the same match, with the halfway pictures drawn, and the game's speed as at 30; the draw switches in the picture, and F1's Hide the HUD ([docs/GAME_CODE.md](docs/GAME_CODE.md#tests)). The speed, cores, closing, pause, slow motion, crash, player log and settings-file ones on Linux only. Listed as skipped where no window can open, without a screen or without OpenGL. | yes; listed as skipped without it |
| `dev_boot`, `dev_boot_menus`, `dev_boot_route`, `dev_boot_route_detects_missing_press`, `dev_boot_route_detects_other_wrestlers`, `dev_boot_route_detects_late_song`, `dev_boot_route2`, `dev_boot_route2_detects_missing_press`, `dev_boot_route3`, `dev_boot_route3_detects_other_screen`, `dev_boot_championship`, `dev_boot_survival`, `dev_boot_round_trip`, `dev_boot_create_wrestler`, `dev_boot_mall_edit`, `dev_boot_mall_shop`, `dev_boot_mall_data` (each with a `..._detects_missing_press`), `dev_boot_demo`, `dev_boot_demo_detects_idle_randoms`, `dev_boot_soak`, `dev_boot_soak_detects_fatal`, `dev_boot_soak_detects_crash`, `dev_boot_route_sixty`, `dev_boot_other_program`, `dev_match_other_program`, `dev_boot_match_option`, `dev_boot_not_built` | Only with game code, except `dev_boot_not_built`, which only a build without it has. The developer boot runs 3,000 frames from the game's boot without a window; on without a button pressed through the menus' title (overlay 3) into the attract demo; along route 1 (`tests/dev_boot/route1.pads`) through the menus and the versus screen into a match; along route 2 (`route2.pads`) into the Smackdown Mall (overlay 5); and along route 3 (`route3.pads`) on through Superstar Options to Clone a Superstar; Single Play's Championship (`championship.pads`) and Survival (`survival.pads`) into their first match; the round trip (`round_trip.pads`): route 1's match ended from the pause menu, the menus again and a second match; and create-a-wrestler into a match (`create_wrestler.pads`): a wrestler made with the editor's default choices and saved, then picked for both sides of an Exhibition match; and the Mall's Edit a Superstar, Shop and Data into their first screens (`mall_edit.pads`, `mall_shop.pads`, `mall_data.pads`): each overlay at the original's frame, and from the menus' load on the original's random seed at every frame and the original's resources, each at its frame, against Project64's recording of the same presses, and nothing wrong in the error log; the attract demo against the original's recording (also what the menus hand over to the match); and 3,000 frames with random buttons on all four controllers, with nothing wrong in the error log. On Linux, outside the asan build, route 1 also runs in a window out of sight at 60 pictures a second, with the same checks. The controls drop one press, pick other wrestlers, open another screen, check a song at Project64's frame, keep the random number of each frame or plant a stop or a crash (not with the sanitizers), and the check must fail. Each program refuses the other's mode ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-developer-boot)). | yes; listed as skipped without it |
| `dev_boot_save_missing`, `dev_boot_save_damaged`, `dev_boot_save_round-trip`, `dev_boot_save_project64`, `dev_boot_save_atomic`, each with its control | Only with game code. The save file of the developer boot ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-save-file)): with no file the game's new save is written to it in the N64's byte order; a damaged file is refused and left as it was; a wrestler made and saved is in the match of a second run with the same file; a Project64 `.fla` is read in, with a copy kept; a write stopped half way leaves the old file whole. The controls (no `--save-file`, a file of the right size, no save in the second run, a file not turned round, no planted stop) must fail the check. | yes; listed as skipped without it |
| `dev_boot_logos_end`, `dev_boot_logos_end_detects_early`, `dev_boot_splash_same`, `dev_boot_splash_picture`, `dev_boot_splash_setting`, `dev_boot_splash_closed` (each with a control), `dev_boot_splash_same-wrong-picture` | Only with game code; the `splash` ones on Linux, in a window out of sight. Frame 319 is the first with the Asmik Ace logo whole, and there the splash screen hands over, by what the game shows. With the splash, the game's frames before it run unseen and the game is the same as without it: the overlays at the same frames and seeds, the same seed log, error log and save file. A picture of the splash shows the red top, a recoloured side and the gold name; F1's Boot setting and `--no-splash` turn it off, and a test's `--window-commands` leaves it out; closing the window during it ends the program with exit code 0. Each control must fail ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-splash-screen)). | yes; listed as skipped without it |
| `dev_boot_window_asan`, `dev_boot_window_asan_menus` (each with a `..._detects_overread` in the asan build) | Only with game code, on Linux. The boot drawn in a window out of sight, to the intro's zoomed pictures and into the menus. In the asan build no wrong read may be reported; without the bytes that the port puts after each block of the game's memory, one must be. | yes; listed as skipped without it |
| `dev_boot_reset_same`, `dev_boot_reset_match` (each with a `...-no-restart`) | Only with game code, on Linux, in a window out of sight. After a Reset the program starts again by itself, once: in the boot the seed at every frame, the error log and the save file are the same as after a plain start with that save, and the developer match plays again. The controls, a Reset that starts nothing, must fail ([docs/GAME_CODE.md](docs/GAME_CODE.md#reset)). | yes; listed as skipped without it |
| `dev_boot_multi_NAME`, `dev_boot_multi_NAME_detects_missing_press` | Only with game code. Multi Play's other match kinds, each along its pad script `tests/dev_boot/NAME.pads` into its match: `tag`, `triple_threat`, `handicap`, `cage`, `royal_rumble`, `pay_per_view`, `king_of_the_ring`, `guest_referee`, `ladder` and `ironman`, checked as route 1 is. Each control leaves out the first press down, and the check must fail ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-developer-boot)). | yes; listed as skipped without it |
| `sound_player_window`, `sound_player_window_names`, `sound_player_window_shown`, `sound_player_window_detects_...` | Only with game code, Linux only. The Sound Player (F1, Enhancements) in a window run of the boot, drawn out of sight and silent: a layered song, a jingle and a song each start, the game starts nothing of its own while they play, and the songs go back to the game when its screen changes or the song is stopped, after which the game's own songs start as without the Sound Player. With the window shown, it has names for the game's 49 entrance songs, a jingle that the game never uses plays and is stopped, and without a command the game runs as with the window hidden, up to the attract demo's match. With the game's requests let through while the songs are held (Turnbuckle Dive's hold), or a song played in the run that is compared, the check must fail. ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-sound-player)). | yes; listed as skipped without it |
| `sound_test_window`, `sound_test_window_detects_silence` | Only with game code, Linux only. The Sound Test (F1, Debug) in a window run of the boot, drawn out of sight and silent: a sample it plays is in the run's sound file from the frame it starts to the frame it is stopped, and everything else, the game's own sound calls too, is as in a run without it. Played at volume 0, the sample must be missed ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-sound-test)). | yes; listed as skipped without it |
| `retrace_clock`, `retrace_clock_...`, `frame_chain`, `frame_chain_...`, `frame_capture` | The clock that gives the match its speed, on displays of several refresh rates and in the Match Inspector's slow motion; one picture's drawing commands from the several lists of a frame; and the capture of a frame's lists, which must refuse broken ones. Planted mistakes must be reported. | no |
| `man_records`, `man_records_...` | The Match Inspector's reader of the four men's records and the match, on made-up records: each field from its place, each man's costume and name, and nothing outside a match. Planted mistakes must be reported. | no |
| `man_events`, `man_events_...` | What the Player Console hears of the four men, on made-up records: each start of an animation, the changes that no one tells of, and nothing outside a match. Planted mistakes must be reported. | no |
| `draw_switches`, `draw_switches_...` | Only with game code. The draw switches on a made-up scene: each hides its own draw group, or the HUD without the pause menu and the fades, in a match only, and gives every node its own group back. Planted mistakes must be reported. | no |
| `viewer_reference` | Only with game code. `tools/viewer_ref.py`, a second, separate reader written in Python, works out from your ROM what the asset viewer's subjects must look like, pixel by pixel, into the build folder. | yes; listed as skipped without it |
| `viewer_check` | Only with game code. The asset viewer draws a corner of the ring from two sides, an effect sprite and a picture with the game's own code, reads each back and compares it with that reference ([docs/VIEWER.md](docs/VIEWER.md)). | yes; listed as skipped without it |
| `viewer_wrong_reference`, `viewer_check_detects_change` | Only with game code. The same check against a reference that is wrong on purpose must fail. | yes; listed as skipped without it |
| `viewer_screenshot_keeps_file` | Only with game code. The viewer must not write a screenshot over a file that is no picture. | yes; listed as skipped without it |
| `archive_check`, `archive_check_...` | Only with game code. The game's archive ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-games-archive)), written from your ROM, gives the game's own loader the same 19458 resources as the ROM, and the same ROM bytes outside them. A changed byte in a resource's file, a byte of the archive damaged on the disk, a stamp from another ROM or of another format, a missing file and a read of what the archive does not hold must each be reported. The archive is deleted afterwards. | yes; listed as skipped without it |
| `archive_extract`, `archive_dev_boot_route`, `archive_dev_match`, `archive_dev_match_rom`, `archive_dev_match_same` (with `archive_folder` and `archive_delete`) | Only with game code. `--extract` writes the archive into the build folder; route 1 of the developer boot runs from it with the same checks as from the ROM, and a short match from it writes the same log as from the ROM. The archive is deleted afterwards. | yes; listed as skipped without it |

### Step 5: play

```
./build/debug/final-mutiny
```

On its first start the program finds your ROM in `source/baserom.z64`, checks it, and writes the game's *archive*,
`nomercy.o2r`, into `build/debug`. From then on it starts from the archive and no longer needs the ROM
([docs/GAME_CODE.md](docs/GAME_CODE.md#the-players-launch)). It keeps all its files in that folder: the archive, its
settings, the save file and its logs. A ROM somewhere else can be given as the first argument
(`./build/debug/final-mutiny /path/to/yourgame.z64`) or with the `FM_ROM` environment variable; a copy of the program
on its own also looks for the ROM, under any name ending in `.z64`, `.n64` or `.v64`, in its folder (the AppImage's
folder, for the AppImage) and in the current folder.

The game starts from its boot: first the port's splash screen, Kane's mask in red, blue, green and purple on a turning
cube above "FINAL MUTINY", for about four seconds (any button ends it sooner), in place of the original's legal screen
and its THQ and JAKKS logos; then, as the N64 does, the Asmik Ace and AKI logos, the intro, the title and the menus,
with its music and sound effects. The cube's pictures are made from your ROM each time the program starts. F1,
Enhancements, Boot brings back the original's logos from the next start, and `--no-splash` does it for one start
([docs/GAME_CODE.md](docs/GAME_CODE.md#the-splash-screen)). Without a button pressed the title waits about a minute,
then shows the menus' title with PRESS START and later the attract demo, a match. You play on controller 1 with the
keyboard or a game pad: Start is the space bar and A is H. F1 shows a menu bar with the settings (the controls in the
Input Editor, and the graphics: fullscreen, VSync, the frame rate (30 as the game makes it, or 60 with a picture halfway
between every two frames), internal resolution, anti-aliasing, texture filter and, on Windows, the renderer), the
debugging windows (among them the Match Inspector, which shows the men of a match as data and pauses, steps and slows
the game: F5 to F8 on the keyboard, [docs/GAME_CODE.md](docs/GAME_CODE.md#the-match-inspector), and whose draw groups
hide the arena, the ring, the wrestlers or the HUD from the picture,
[docs/GAME_CODE.md](docs/GAME_CODE.md#draw-groups); the Player Console,
which shows each man live and logs every animation that the game starts on him,
[docs/GAME_CODE.md](docs/GAME_CODE.md#the-player-console); and the Sound Test, which plays the raw samples of the
game's sound banks, [docs/GAME_CODE.md](docs/GAME_CODE.md#the-sound-test)) and the log level, the Enhancements menu
(Boot: the splash screen or the original's logos; Hide the HUD, which leaves the meters, names and timer out of a
match's picture, but not the pause menu; the Sound Player, which plays the game's songs, sound effects and menu
sounds, and names the entrance songs and their wrestlers,
[docs/GAME_CODE.md](docs/GAME_CODE.md#the-sound-player)), and Reset and Quit at its right end. Reset, or Ctrl+R, starts
the game again from its boot, as switching the console off and on does; the save and the settings are written first
([docs/GAME_CODE.md](docs/GAME_CODE.md#reset)). No game pad button opens the menu bar or resets the game. On a Steam
Deck in Game Mode, which has no keyboard, give a spare button, such as a back grip, the keyboard's F1 in Steam's
controller layout for the game ([docs/GAME_CODE.md](docs/GAME_CODE.md#a-match-in-a-window)). Close the window to end it.

The game's saves (the options, created wrestlers and the rest) are kept in `final-mutiny.flash` beside the program,
the cartridge's flash in the N64's byte order. A Project64 save (`WWF No Mercy.fla`) can be used as the save file as
it is ([docs/GAME_CODE.md](docs/GAME_CODE.md#the-save-file)). Delete the file to start from no save.

The program ends with exit code 0 when the window is closed, 1 when no ROM is found or the file is not an N64 ROM, and
2 for an N64 ROM that is not the supported one; started without a terminal, it shows these problems in a message box.

### The developer programs

`final-mutiny-match`, built beside it with game code, finds the ROM, checks it, and prints its size, byte order,
internal name and checksum, and whether it is the supported one. It looks for the ROM in this order: the first
argument, the `FM_ROM` environment variable, `baserom.z64` in the current folder, then `baserom.z64` in the
decompilation's folder. It then loads every resource of the ROM with the game's own loader and prints how many there
are; `--res ID` loads only resource ID (1 to 19458, or in hex such as `0x1EF`) and prints its first bytes. A build
without game code makes only `final-mutiny`, which then only checks the ROM.

`final-mutiny-match` can also play a match of the game without the menus. In a window, at the N64's speed:

```
./build/debug/final-mutiny-match --dev-match
```

Without a window, as fast as the computer can:

```
./build/debug/final-mutiny-match --dev-match --headless
```

runs The Rock against Steve Austin, both played by the computer, from the start to the end in a few seconds, checks the
run and says how it went. In the window you play The Rock on controller 1 (the keyboard, or the first game pad) against
the computer's Steve Austin; without a window the computer plays both. Options choose other matches, who plays
(`--players N`, 0 to 4), a pad script or the pad bot that presses the buttons, a recording of every button press to
replay later (`--record-pads`, `--replay-pads`), several matches from one seed (`--matches N`) and a log of every frame;
[docs/GAME_CODE.md](docs/GAME_CODE.md#a-match-in-a-window) lists them. It ends with exit code 0 for the supported ROM,
1 when no ROM is found, the file is not an N64 ROM, the arguments are wrong, or a match fails a check, and 2 for an N64
ROM that is not the supported one. `--dev-match` without a ROM, or without a screen or OpenGL for its window, ends
with 77, which CTest reports as a skipped test.

The developer boot is the game's own program with `--dev-boot FRAMES`: the game from its boot, read from the ROM
rather than the archive, in a window until it is closed (`--dev-boot 0`), or without one for a number of frames:

```
./build/debug/final-mutiny --dev-boot 0
./build/debug/final-mutiny --dev-boot 3000 --headless
```

A pad script can press the buttons for you, as `tests/dev_boot/route1.pads` does from the title through Exhibition
into a match, and `tests/dev_boot/route2.pads` into the Smackdown Mall (R, R to Commissioner, A on Smackdown Mall):

```
./build/debug/final-mutiny --dev-boot 5200 --headless --pad-script tests/dev_boot/route1.pads
./build/debug/final-mutiny --dev-boot 0 --pad-script tests/dev_boot/route2.pads
```

`--error-log FILE` names the error log, a plain text file of what went wrong or was skipped, each line with its frame
(each overlay load, a stop with its reason, a crash's report); without it the boot writes `dev_boot_errors.log` in the
current folder. A run without a window or with a pad script uses no save file, unless `--save-file FILE` names one.
[docs/GAME_CODE.md](docs/GAME_CODE.md#the-developer-boot) lists its options.

### The test window: hello

```
./build/debug/hello
```

`hello` uses no game code and no ROM. It opens a LibUltraShip window and draws a test picture made of N64 drawing
commands, at the game's 480x240 resolution shown at 4:3: on a dark background, a shaded triangle, three ring ropes and
a square that moves across, and above them the shapes and eight palette squares that test LibUltraShip patches 0003 to
0006 (the comment at the top of `hello/main.cpp` describes them all). Close the window to end it.

| Command | What it does |
| :-- | :-- |
| `hello --check --frames 30` | Draws 30 frames. After the third, it reads the picture back and checks it: the markers in two corners, that each shape fills exactly its box, and that each palette square has the right colours. It prints a `check:` line for each, and ends with exit code 0 when all pass, 2 when one fails or the check could not be made, and 1 when it could not start (an option it does not know, no screen to open a window on, no OpenGL 3.0 or newer, or a log or `f3d.o2r` it could not open). |
| `hello --frames 600` | Draws 600 frames and prints how long they took. |

`hello` keeps its log (`logs/hello.log`), its settings (`hello.cfg.json`) and its window layout (`imgui.ini`) beside
itself, in `build/debug`. Under WSL it draws with the GPU through Direct3D 12 when it can; set `GALLIUM_DRIVER=llvmpipe`
to draw on the CPU instead. On Windows it draws with OpenGL, and with DirectX 11 where OpenGL cannot draw.

In the `asan` build, LeakSanitizer may report, as `hello` ends, a few blocks that the graphics driver or SDL's sound
backend keep until the program ends, and it then changes the exit code to 1. The reports name the driver's or SDL's
files, not the port's. To run without them where OpenGL comes from Mesa (as under WSL), draw on the CPU with no sound
device:
`GALLIUM_DRIVER=llvmpipe SDL_AUDIO_DRIVER=dummy ./build/asan/hello --check --frames 30`. Or turn only the leak report
off with `ASAN_OPTIONS=detect_leaks=0`; memory errors and undefined behaviour still stop the program.

### The asset viewer: viewer

```
cd build/debug
./viewer
```

With game code, `viewer` loads a corner of the ring, an effect sprite or a picture from your ROM with the game's own
loader, turns it into display lists with the game's own functions, and draws them. `./viewer` shows the corner turning,
`./viewer --sprite` the sprite and `./viewer --picture` the picture; other ids choose other models, sprites and
pictures, and F1 shows a menu with LibUltraShip's Gfx Debugger. [docs/VIEWER.md](docs/VIEWER.md) explains all of it,
and its check, `viewer --check`, which the tests run.

### Build presets

A *preset* is a named set of build settings, kept in `CMakePresets.json`. Each one builds into its own folder,
`build/<preset>`. Use the same name in all three commands: `cmake --preset NAME`, `cmake --build --preset NAME` and
`ctest --preset NAME`.

| Preset | What it builds |
| :-- | :-- |
| `debug` | No optimisation and full debug information. Use this one while working on the code. |
| `relwithdebinfo` | Optimised and still debuggable. |
| `asan` | `debug` with AddressSanitizer and UndefinedBehaviorSanitizer, which report memory errors and undefined behaviour as the program runs. |
| `windows-debug`, `windows-relwithdebinfo` | Only on Windows, compiled with clang-cl, with the whole game when the decompilation is beside the repository ([Building on Windows](#building-on-windows-visual-studio)). CI and the releases build `windows-relwithdebinfo`. |

### Debugging in an editor

**VS Code** (connected to WSL): open the `final-mutiny` folder and install the C/C++ and CMake Tools extensions it
suggests. In the Run and Debug view, pick "Debug Final Mutiny" (the game, as a player starts it), "Debug Final Mutiny:
one resource", "Debug hello window" or "Debug asset viewer" and press F5: VS Code builds that program and starts it
under the debugger. The first time, CMake Tools asks for a configure
preset: pick Debug. F7 only builds.

**The tests and their windows in VS Code.** Terminal, Run Task... lists them (`.vscode/tasks.json`); each builds first:

| Task | What it does |
| :-- | :-- |
| Test: everything, with the test windows | Every test. Small windows open, draw and close by themselves. "Tasks: Run Test Task" in the Command Palette starts it too. |
| Test: everything, no windows | The same tests, drawn out of sight. |
| Test: only the drawing (viewer) | Compares what the viewer draws with a reference, pixel by pixel. |
| Show: the game | The game as a player starts it, in its window. |
| Show: a match | A match of the game between two computer players, in its window. |
| Show: ring corner post (model), effect sprite, picture, hello window | One window that stays open. In the viewer, F1 shows the menu bar, with Quit at its right end. |

Ctrl+Shift+B builds. The same three views and the pixel test are in the Run and Debug view as "Viewer: ...", to run
them under the debugger with breakpoints in the game's functions. These entries need no choice in CMake Tools. The tests
of the game's code and the views need the decompilation and its `baserom.z64` in place, as above.

**Visual Studio, building in WSL**: install the "Linux and embedded development with C++" workload, run
`sudo apt install rsync zip` in WSL as well (Visual Studio copies files with them), open the `final-mutiny` folder, and
pick the WSL target in the toolbar. Visual Studio uses the same presets, and debugs with gdb inside WSL. To build and
debug the Windows program itself, see the next section.

## Building on Windows (Visual Studio)

Visual Studio 2026 and 2022 both build it; CI and the releases use 2022.

The Windows program is built by clang-cl, the Clang that comes with Visual Studio: the game's C needs GNU C and Clang's
options, which Visual Studio's own compiler (cl) does not take. clang-cl uses Visual Studio's libraries, linker and
debug information, so the program steps in Visual Studio's debugger like any other, the game's C too.

**Step 1: install.** In the Visual Studio Installer, the "Desktop development with C++" workload, and among its optional
parts "C++ Clang Compiler for Windows" (clang-cl) and "C++ CMake tools for Windows"; then Git for Windows and Python 3
(python.org; tick "Add python.exe to PATH"), which CMake uses to write the C of the game's variables.

**Step 2: get the code, on the Windows disk.** A copy inside WSL cannot be built from Windows. In a Command Prompt:

```
mkdir C:\src
cd C:\src
git clone --recursive https://github.com/soulsdweeb212/final-mutiny.git
git clone --branch port-groundwork https://github.com/soulsdweeb212/wwf-no-mercy.git source
```

The decompilation must be the folder `source` beside `final-mutiny`, as on Linux ([docs/GAME_CODE.md](docs/GAME_CODE.md)).
Without its ROM data it compiles the game files in its kept lists, as CI does.

**Step 3: build in Visual Studio.** File, Open, Folder..., and choose `C:\src\final-mutiny`. Visual Studio reads
`CMakePresets.json`: pick "Windows Debug" in the toolbar's configuration list (or "Windows RelWithDebInfo", optimised
and still debuggable). The first configure downloads vcpkg into `build\_vcpkg` and builds SDL3, GLEW, libzip and the
other libraries LibUltraShip uses, which takes a while; later configures reuse them. The Output window's CMake pane must
show `Game code: final-mutiny is the player's program, with the whole game`. Build, Build All builds everything.

**Step 4: run and debug.** Choose `final-mutiny.exe` as the startup item (the toolbar's green arrow) and press F5. The
program looks for its files in its own folder, `build\windows-debug`: put your ROM there before the first start, which
writes `nomercy.o2r` there, or give the ROM's path as the program's first argument (Debug, Debug and Launch Settings for
final-mutiny.exe, `"args": [ "C:\\path\\to\\your.z64" ]`). Breakpoints in the decompilation's files (`source\src\...`)
work as in the port's own.

**From a command prompt**, the same build and the tests, in Visual Studio's "x64 Native Tools Command Prompt" (Start menu):

```
cd C:\src\final-mutiny
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

After changing to another Visual Studio, configure once with `cmake --fresh --preset windows-debug`: the build folder
still names the old one's tools.

Set `FM_ROM` to your ROM's path first (`set FM_ROM=C:\path\to\your.z64`) to run the tests that need it. Unplug game pads for
the tests, or hide them with `set SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x0000/0x0000`: the window tests read them.

## Continuous integration

After every push, GitHub builds and tests the port on Linux (GCC) and on Windows (clang-cl), and checks hello's picture
on both; a second job on each builds it with the game's code from the decompilation and runs its tests. A version tag
builds a release. [docs/CI.md](docs/CI.md) explains how it works, what each step does, how to run the same steps on your
own computer (including a native Windows build), and how to add to it.

## LibUltraShip and its patches

`lib/libultraship` is pinned to LibUltraShip commit `759b13401cd6903daa67a00a753066f791622e78`. Configuring applies the
fixes in `cmake/patches/libultraship` to the submodule's files; `git status` does not list the files they change. Each
patch begins with a description of the bug and of what it changes. Patches 0001 to 0013 come from
[Turnbuckle Dive](https://github.com/soulsdweeb212/turnbuckle-dive), which found them while porting WCW/nWo Revenge,
so their descriptions give Revenge's code as the example. The table says where No Mercy's code uses what each one
fixes; "general" means the fix is not about a drawing command.

| Patch | What it fixes | Where No Mercy needs it |
| :-- | :-- | :-- |
| 0001 | The window's fullscreen flag and its key and mouse callbacks had no starting value, so a window could start fullscreen. | general |
| 0002 | The download of `stb_image.h` had no checksum, so an offline configure left an empty file. | general (the build) |
| 0003 | `gSPForceMatrix` was ignored. | `func_800028B4` sends it for each of a model's matrices; `hello --check` tests it |
| 0004 | `gSPModifyVertex` handled only texture coordinates. | screen positions in 28 files, texture coordinates in 24 and colours in 4, for example `func_800DB2A4_ovl1`; `hello --check` tests it |
| 0005 | Palettes were always read as RGBA16, never as IA16. | the IA16 palette type in 6 files, for example `func_80139B90_ovl5`; `hello --check` tests it |
| 0006 | Texels tagged IA or I were not looked up in the palette while palettes were on. | `func_80139B90_ovl5` loads IA texels with an IA16 palette on; `hello --check` tests it |
| 0007 | The OpenGL renderer's record of bound textures went wrong, and a single-texture scene turned black. | general |
| 0008 | The colour combiner could not use the vertices' alpha (shade alpha) as a colour. | the combine mode `FC15FE2B FFFFF3F9` in `func_8000D688`, `func_8000E784` and `func_80010314` |
| 0009 | A cached texture was not decoded again when its bytes changed in place. | general; where No Mercy changes textures in place is not known yet |
| 0010 | The crash window sent users to a support channel that does not exist. | general |
| 0011 | The settings and logs were written to the folder the program was started from. | general |
| 0012 | A texture with a mask smaller than its tile did not repeat as the RDP repeats it. | not known yet |
| 0013 | The DirectX window's members had no starting values, which crashed or hung it on Windows. | general |
| 0014 | On Windows vcpkg was cloned at its newest commit, so a new SDL3 release could break the build (as SDL3's 3.5.2 preview did on 2026-12-23); it is now one fixed commit. | general (the Windows build); Final Mutiny's own |
| 0015 | In a Windows Debug build the logger took a console program's output away into a new console, so the tests could not read it. | general (`windows-debug`); Final Mutiny's own |

When a pull moves the submodule to another commit, undo the patches first, then update it and configure again:

```
git -C lib/libultraship checkout -- .
git submodule update --init
cmake --preset debug
```

## Licence

The code in this repository is MIT licensed (see [LICENSE](LICENSE)). Parts of it are adapted from
[Turnbuckle Dive](https://github.com/soulsdweeb212/turnbuckle-dive), a LibUltraShip port of WCW/nWo Revenge (MIT,
Copyright (c) 2026 soulsdweeb212); each such file says so at its top.

The programs are built with LibUltraShip and its Fast3D renderer (MIT), SDL3 (zlib licence), Dear ImGui (MIT) and the
other libraries LibUltraShip uses, each licensed by its authors; a release carries their notices in
`THIRD-PARTY-NOTICES.txt` ([docs/CI.md](docs/CI.md#releases)).
`lib/SDL_GameControllerDB` holds SDL_GameControllerDB's list of game pads (zlib licence, its `LICENSE` beside it), which
the build copies beside the programs as `gamecontrollerdb.txt` and `gamecontrollerdb.LICENSE.txt`.

A build with game code compiles the game's C from the decompilation, which is licensed under the GNU GPL version 3. A
program built with it, including any release, is distributed under the terms of the GPL version 3, with the source of
both repositories public.
