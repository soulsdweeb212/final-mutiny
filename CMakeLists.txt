# 3.25: add_subdirectory and FetchContent take SYSTEM (cmake/libultraship.cmake).
cmake_minimum_required(VERSION 3.25)

project(final-mutiny
    VERSION 0.0.3
    DESCRIPTION "Native PC port of No Mercy (Nintendo 64) built on LibUltraShip"
    LANGUAGES C CXX)

option(FM_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(FM_BUILD_HELLO "Build hello, the LibUltraShip window test (needs the lib/libultraship submodule)" ON)

# The decompilation, cloned beside this repository as "source" (github.com/soulsdweeb212/wwf-no-mercy). Its game C is
# compiled in place from that folder (docs/GAME_CODE.md); this repository keeps no copy of it. Its baserom.z64 is also
# one of the places where the program and the tests look for the ROM.
set(FM_DECOMP_DIR "${CMAKE_SOURCE_DIR}/../source" CACHE PATH "The No Mercy decompilation's folder")
get_filename_component(FM_DECOMP_DIR "${FM_DECOMP_DIR}" ABSOLUTE)
if(EXISTS "${FM_DECOMP_DIR}/baserom.z64")
    message(STATUS "ROM: found the decompilation's ${FM_DECOMP_DIR}/baserom.z64")
else()
    message(STATUS "ROM: none in ${FM_DECOMP_DIR}; give its path as an argument or in FM_ROM (the ROM test is skipped)")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# On Windows, LibUltraShip and the libraries vcpkg builds for it use the static C runtime, and MSVC refuses to link
# code built for different runtimes, so every target here uses it too.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# MSVC is also set for clang-cl, which reports itself as Clang but takes MSVC-style options.
# -fno-sanitize-recover=undefined: undefined behaviour stops the program at its first report, as a memory error does.
# By default UndefinedBehaviorSanitizer prints its report and lets the program run on, and end with exit code 0.
if(FM_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# The port's own code is compiled strictly: C17 and C++20 without compiler extensions, with warnings on. Third-party
# code (LibUltraShip, SDL) keeps its own settings, and the game C from the decompilation (added in a later step) gets
# its own, because it was written for KMC GCC 2.7.2.
function(fm_strict target)
    set_target_properties(${target} PROPERTIES
        C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    if(MSVC)
        # clang-cl reads -Wall as -Weverything, so it gets /W4 like cl. Calling an undeclared function is an error.
        # _CRT_SECURE_NO_WARNINGS: MSVC warns about standard C functions such as fopen and getenv and suggests its
        # own fopen_s family instead, which other systems do not have.
        target_compile_options(${target} PRIVATE /W4)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>)
        else()
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C>:/we4013>)
        endif()
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
            $<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>)
    endif()
endfunction()

# fm_game_options(TARGET OPTION ...) adds GCC's and Clang's options to a target with the game's settings (below), each
# through /clang: on clang-cl, which takes Clang's own options that way.
function(fm_game_options target)
    set(options ${ARGN})
    if(MSVC)
        list(TRANSFORM options PREPEND /clang:)
    endif()
    target_compile_options(${target} PRIVATE ${options})
endfunction()

# The settings for the game's C. It was written for KMC GCC 2.7.2 on the N64; these settings make GCC and Clang read it
# the same way for a 64-bit PC, and stop the build on code that would cut a 64-bit pointer down to 32 bits. The build
# type's own options still apply, so a Debug build keeps its debug information (-g) and no optimisation, and the game's
# C can be stepped through in a debugger. Every game file gets its settings from this one function. The decompilation's
# tools/port_check.py compiles single files with the same settings; keep the two the same.
#
# On Windows the compiler is clang-cl: Clang with Visual Studio's options, libraries and linker. It takes Clang's own
# options when each has "/clang:" before it (fm_game_options), so the game's C gets exactly the same settings as on
# Linux and is read the same way. What differs on 64-bit Windows (a long is 32 bits there) is the decompilation's
# docs/port.md's to say; the checks below on pointers cut down to 32 bits stop the build wherever a pointer would go
# through one.
# Adapted from Turnbuckle Dive's td_game_code() (MIT, Copyright (c) 2026 soulsdweeb212).
function(fm_game_code target)
    # C17 with GNU extensions (-std=gnu17): the game's C uses GCC extensions, and old-style "()" declarations, which the
    # newer C23 rejects. CMake would give clang-cl the standard without the extensions, so it gets the option itself.
    if(MSVC)
        target_compile_options(${target} PRIVATE /clang:-std=gnu17)
    else()
        set_target_properties(${target} PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS ON)
    endif()
    # The game's headers: common.h, and port.h and port_decls.h, which common.h includes at its end.
    target_include_directories(${target} PRIVATE ${FM_DECOMP_DIR}/include)
    target_compile_definitions(${target} PRIVATE
        # Selects the PC version wherever a game file or port.h has one (#ifdef TARGET_PC).
        TARGET_PC
        # Selects the C versions of the functions that the N64 build takes from hand-written assembly.
        NON_MATCHING
        # Selects, where a file has one, a version of the code without the undefined behaviour that the original keeps
        # in order to match the ROM.
        AVOID_UB
        # The display-list format the game uses (F3DEX2), the one LibUltraShip is built for too.
        F3DEX_GBI_2)
    fm_game_options(${target}
        # The game reads the same memory through pointers of different types; this stops the compiler from assuming
        # that such reads and writes never touch the same bytes.
        -fno-strict-aliasing
        # A signed integer that overflows wraps around, as on the N64's CPU, instead of being undefined behaviour.
        -fwrapv
        # Plain char is signed, as on the N64 (on ARM Linux it would be unsigned).
        -fsigned-char
        # No fused multiply-add: the N64 rounds a*b before it adds c, and rounding once instead of twice can change a
        # float result.
        -ffp-contract=off
        # Local variables in memory start as zero, and with Clang (or without optimisation) the others too. GCC does not
        # do that for a number that it keeps in a register from -Og on: a read before the first write gives any value
        # there. The places that GCC and Clang name were read: none of them can happen in a match.
        -ftrivial-auto-var-init=zero
        # A call to a function that has no declaration: the compiler would take its result as a 32-bit int, which cuts
        # a returned 64-bit pointer in half.
        -Werror=implicit-function-declaration
        # A pointer stored in an integer, or an integer in a pointer, without a cast.
        -Werror=int-conversion
        # A pointer cast to a smaller integer, or such an integer cast to a pointer: on the N64 both are 32 bits, on a
        # 64-bit PC the pointer would lose its upper half.
        -Werror=pointer-to-int-cast -Werror=int-to-pointer-cast)
    target_compile_options(${target} PRIVATE
        # In the asan preset, Clang's UndefinedBehaviorSanitizer also compares the type of a function with the type of
        # the pointer it is called through, down to the names of the records. The game's tables of functions never pass:
        # each game file declares the records for itself. The decompilation's tools/port_calls.py compares the two sides
        # of the game's calls instead. GCC has no such check.
        $<$<AND:$<BOOL:${FM_SANITIZE}>,$<C_COMPILER_ID:Clang>>:-fno-sanitize=function>)
    # In a Debug build, the debug information also holds the game's macros, so a debugger knows their names. Clang
    # needs an option of its own for that. Visual Studio's debug information (clang-cl's) has no macros.
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:Debug>:-g3>
            $<$<AND:$<CONFIG:Debug>,$<C_COMPILER_ID:Clang>>:-fdebug-macro>)
    endif()
endfunction()

# The warnings that files of our own compiled with the game's settings (the viewer's viewer_game.c) are held to, as the
# port's other code is: -Wall -Wextra (-Wpedantic is left out: the game's headers use GCC extensions on purpose), or on
# clang-cl /W4, since clang-cl reads -Wall as every warning there is.
if(MSVC)
    set(FM_GAME_WARNINGS /W4)
else()
    set(FM_GAME_WARNINGS -Wall -Wextra)
endif()

# The warnings that are off for the game files themselves (cmake/match.cmake says why), for fm_game_options.
set(FM_GAME_QUIET -Wno-incompatible-pointer-types -Wno-pointer-sign)
if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
    list(APPEND FM_GAME_QUIET -Wno-deprecated-non-prototype)
endif()

# Game code is built when the decompilation is there, with the game's PC code and the map of the game's variables, the
# compiler is GCC or Clang, whose options and extensions the game's C needs (on Windows, clang-cl), and there is a
# Python 3, which writes the C of those variables. Otherwise the build leaves it out and final-mutiny only checks the
# ROM: on CI's jobs without a copy of the decompilation, and with Visual Studio's own compiler, cl. Configure prints
# which case it is.
find_package(Python3 COMPONENTS Interpreter)
set(FM_GAME_CODE OFF)
if(MSVC AND NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
    message(STATUS "Game code: not built (the game's C needs GCC or Clang, and this is Visual Studio's own compiler, "
                   "cl; the presets windows-debug and windows-relwithdebinfo use its clang-cl)")
elseif(NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    message(STATUS
        "Game code: not built (the game's C needs GCC or Clang, and this compiler is ${CMAKE_C_COMPILER_ID})")
elseif(NOT EXISTS ${FM_DECOMP_DIR}/include/common.h)
    message(STATUS "Game code: not built (no decompilation in ${FM_DECOMP_DIR}; set FM_DECOMP_DIR to its folder)")
elseif(NOT EXISTS ${FM_DECOMP_DIR}/include/port.h)
    # include/port.h starts the game's PC code (the decompilation's docs/port.md). A branch of the decompilation
    # without it has none of that code, and its game files would stop the build here with errors.
    message(STATUS "Game code: not built (${FM_DECOMP_DIR} has no include/port.h, the start of the game's PC code: "
                   "check out the decompilation's port-groundwork branch)")
elseif(NOT EXISTS ${FM_DECOMP_DIR}/port/game_vars.tsv)
    message(STATUS "Game code: not built (${FM_DECOMP_DIR} has no port/game_vars.tsv, the map of the game's variables: "
                   "update the decompilation's port-groundwork branch)")
elseif(NOT Python3_FOUND)
    message(STATUS "Game code: not built (no Python 3, which writes the C of the game's variables)")
else()
    set(FM_GAME_CODE ON)
    message(STATUS "Game code: compiled from ${FM_DECOMP_DIR}")
endif()

# Our port code, linked into the program and the tests. Besides the ROM check, it holds what the game's C calls in the
# port: port.h's functions (src/port.c, port_rom_read in src/rom.c, and the heap in src/game_heap.c), the Nintendo and
# sound functions (src/game_sdk.c; the flash and the paks in src/game_saves.c), the handles (src/slots.c), the filling
# of the game's variables (src/game_vars_fill.c, src/overlay.c, src/game_data.c) and the resources' byte order
# (src/res_convert.c). It also has the resource log (src/res_log.c, src/log_file.c) and the crash report
# (src/crash_report.c) for the programs that use them, the player's console log (src/console_log.c), the Reset that
# starts the program again (src/restart.c), and the step in which a finished save file or archive takes the place of the
# old one (src/file_replace.c). All of it is built even without game code, so CI compiles it with both of its compilers;
# what needs the game's variables is only linked into a program that uses game code.
add_library(fm_core STATIC
    src/rom.c
    src/sha1.c
    src/port.c
    src/log_file.c
    src/error_log.c
    src/console_log.c
    src/restart.c
    src/file_replace.c
    src/res_log.c
    src/crash_report.c
    src/game_heap.c
    src/slots.c
    src/game_vars_fill.c
    src/overlay.c
    src/game_data.c
    src/game_sdk.c
    src/audio/music.c
    src/game_saves.c
    src/res_convert.c
    src/dev/retrace_clock.c
    src/audio/sound.c
    src/audio/sound_bank.c
    src/audio/sound_dump.c
    src/audio/sound_test_voice.c
    src/audio/synth.c
    src/audio/vadpcm.c)
# The game's threads (src/game_sdk.c) are threads of the system: pthreads, or Windows' own.
find_package(Threads REQUIRED)
# The crash report (src/crash_report.c) looks up the names of functions, which needs libdl on some Linux systems.
target_link_libraries(fm_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
target_include_directories(fm_core PUBLIC src)
fm_strict(fm_core)
target_compile_definitions(fm_core PRIVATE FM_DECOMP_ROM="${FM_DECOMP_DIR}/baserom.z64")

if(FM_GAME_CODE)
    # The game files this build uses so far, compiled in place from the decompilation (docs/GAME_CODE.md says what each
    # one does): the game's ROM loader and heap; the functions that build a model part's vertices and display lists
    # from its mesh, texture and palette, and an effect sprite's; and overlay 1's functions that draw a picture in
    # tiles. INTERFACE: whatever links fm_game also links fm_core, which has the port functions and the game data these
    # files use, but the game files themselves do not see our headers: port.h and port_decls.h declare those for them.
    add_library(fm_game STATIC
        ${FM_DECOMP_DIR}/src/main/func_8000062C.c
        ${FM_DECOMP_DIR}/src/main/func_800007D4.c
        ${FM_DECOMP_DIR}/src/main/func_8000093C.c
        ${FM_DECOMP_DIR}/src/main/func_80003AB0.c
        ${FM_DECOMP_DIR}/src/main/func_80003BD0.c
        ${FM_DECOMP_DIR}/src/main/func_80003C94.c
        ${FM_DECOMP_DIR}/src/main/func_80003D64.c
        ${FM_DECOMP_DIR}/src/main/func_8000BEB0.c
        ${FM_DECOMP_DIR}/src/main/func_8000C1A8.c
        ${FM_DECOMP_DIR}/src/main/func_8000C314.c
        ${FM_DECOMP_DIR}/src/main/func_8000C398.c
        ${FM_DECOMP_DIR}/src/main/func_8000C674.c
        ${FM_DECOMP_DIR}/src/main/func_8000C8CC.c
        ${FM_DECOMP_DIR}/src/main/func_8000CA18.c
        ${FM_DECOMP_DIR}/src/main/func_8000E784.c
        ${FM_DECOMP_DIR}/src/main/func_8000F278.c
        ${FM_DECOMP_DIR}/src/main/func_8000F944.c
        ${FM_DECOMP_DIR}/src/main/func_8001072C.c
        ${FM_DECOMP_DIR}/src/main/func_80010800.c
        ${FM_DECOMP_DIR}/src/main/func_80010980.c
        ${FM_DECOMP_DIR}/src/main/func_800109E8.c
        ${FM_DECOMP_DIR}/src/main/func_80023250.c
        ${FM_DECOMP_DIR}/src/ovl1/func_800DACD8_ovl1.c
        ${FM_DECOMP_DIR}/src/ovl1/func_800E1448_ovl1.c)
    fm_game_code(fm_game)
    # The match's variables (cmake/match.cmake), which these files read too.
    target_link_libraries(fm_game INTERFACE fm_game_vars fm_core)

    # Compiled with the game's settings but never linked: it stops the build if src/game.h and the decompilation's
    # port.h and port_decls.h ever declare what they share differently (src/game_check.c explains how). fm_game
    # depends on it, so the check also runs when only one program is built.
    add_library(fm_game_check OBJECT src/game_check.c)
    fm_game_code(fm_game_check)
    target_include_directories(fm_game_check PRIVATE src)
    add_dependencies(fm_game fm_game_check)

    # The reader of where everything 3D is in a frame, for 60 pictures a second (src/frame_scene.h). It reads the game's
    # records by their types, so it has the game's settings, plus the warnings the port's own code is held to. The two
    # game programs link it; the window gets it as a function (MatchWindowOptions.read_scene).
    add_library(fm_frame_scene OBJECT src/frame_scene.c)
    fm_game_code(fm_frame_scene)
    target_include_directories(fm_frame_scene PRIVATE src)
    target_compile_options(fm_frame_scene PRIVATE ${FM_GAME_WARNINGS})

    # The draw switches (src/draw_switches.h), which write to the game's records by their types, in the same way.
    add_library(fm_draw_switches OBJECT src/draw_switches.c)
    fm_game_code(fm_draw_switches)
    target_include_directories(fm_draw_switches PRIVATE src)
    target_compile_options(fm_draw_switches PRIVATE ${FM_GAME_WARNINGS})

    # Our code that calls the game's loader, used by the program and the rom_loader test. WHOLE_ARCHIVE: every game
    # file in fm_game goes into each program that uses game code, even a file that nothing calls yet, so the link names
    # every function or variable that a game file needs and the build does not have yet. From a plain static library
    # the linker would take only the files that are called, and leave out what the others are missing.
    add_library(fm_resources STATIC src/resources.c)
    target_link_libraries(fm_resources PUBLIC "$<LINK_LIBRARY:WHOLE_ARCHIVE,fm_game>")
    fm_strict(fm_resources)
endif()

if(FM_GAME_CODE)
    include(cmake/match.cmake)
endif()
if(TARGET fm_match)
    # The whole game, final-mutiny (src/dev/dev_boot.c): it takes the match's game files and more.
    include(cmake/boot.cmake)
endif()

# The developer program, final-mutiny-match, built when there is game code: the game's ROM loader on single resources
# (--res) and, with the match's game files, matches without the menus (--dev-match).
if(FM_GAME_CODE)
    add_executable(final-mutiny-match src/main.c)
    target_link_libraries(final-mutiny-match PRIVATE fm_core)
    fm_strict(final-mutiny-match)
    target_compile_definitions(final-mutiny-match PRIVATE FM_VERSION="${PROJECT_VERSION}")
    # The program file keeps the names of its functions, the game's too, for the crash report (src/crash_report.c).
    set_target_properties(final-mutiny-match PROPERTIES ENABLE_EXPORTS ON)
    if(TARGET fm_match)
        # The match's game files (src/dev/dev_match.c). The game's ROM loader is among those files, so it must not link
        # fm_resources as well, only the code that calls the loader.
        target_sources(final-mutiny-match PRIVATE src/resources.c src/dev/dev_match.c src/dev/dev_memory.c
                                                  src/dev/dev_pads.c src/dev/draw_log.c src/dev/frame_capture.c
                                                  src/dev/man_records.c
                                                  src/dev/match_log.c src/dev/match_setup.c src/dev/men_log.c
                                                  src/dev/roster.c
                                                  $<TARGET_OBJECTS:fm_frame_scene>
                                                  $<TARGET_OBJECTS:fm_draw_switches>)
        target_link_libraries(final-mutiny-match PRIVATE fm_match)
        target_compile_definitions(final-mutiny-match PRIVATE FM_GAME_CODE FM_MATCH)
    else()
        # Without the match, the program runs the game's ROM loader after the ROM check (src/main.c).
        target_link_libraries(final-mutiny-match PRIVATE fm_resources)
        target_compile_definitions(final-mutiny-match PRIVATE FM_GAME_CODE)
    endif()
endif()

# Where the whole game cannot be built (no game code, as on CI), final-mutiny only checks the ROM.
if(NOT TARGET final-mutiny)
    add_executable(final-mutiny src/main.c)
    target_link_libraries(final-mutiny PRIVATE fm_core)
    fm_strict(final-mutiny)
    target_compile_definitions(final-mutiny PRIVATE FM_VERSION="${PROJECT_VERSION}")
    set_target_properties(final-mutiny PROPERTIES ENABLE_EXPORTS ON)
endif()

include(CTest)
if(BUILD_TESTING)
    # sha1 and rom_order need no ROM. rom_check needs the player's ROM and is skipped without one (exit code 77).
    foreach(test sha1 rom_order)
        add_executable(test_${test} tests/test_${test}.c)
        target_link_libraries(test_${test} PRIVATE fm_core)
        fm_strict(test_${test})
        add_test(NAME ${test} COMMAND test_${test})
    endforeach()
    add_executable(test_rom tests/test_rom.c)
    target_link_libraries(test_rom PRIVATE fm_core)
    fm_strict(test_rom)
    add_test(NAME rom_check COMMAND test_rom)
    set_tests_properties(rom_check PROPERTIES SKIP_RETURN_CODE 77)

    # The sample banks and the ADPCM decoder, the synthesizer, and the Sound Test's voice on it (tests/sound/bank.c,
    # synth.c and test_voice.c say what they check); skipped without the ROM. Each control plants a fault, which the
    # test must report.
    foreach(test sound_bank sound_synth sound_test_voice)
        string(REPLACE "sound_" "" test_file ${test})
        add_executable(${test} tests/sound/${test_file}.c)
        target_link_libraries(${test} PRIVATE fm_core $<$<PLATFORM_ID:Linux>:m>)
        fm_strict(${test})
        add_test(NAME ${test} COMMAND ${test})
        set_tests_properties(${test} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
    # The synthesizer against a Project64 recording of the original (tests/sound/replay.c says how): a tool, not a test.
    add_executable(synth_replay tests/sound/replay.c)
    target_link_libraries(synth_replay PRIVATE fm_core $<$<PLATFORM_ID:Linux>:m>)
    fm_strict(synth_replay)

    # The console log's ways of copying the output into its file (tests/console_log/main.c says what it checks): no ROM
    # needed. The control no-copy opens each copying mode as file only, which the test must report, for the lines
    # printed while the log is open and for those printed before it opened. The control console-first plants the old
    # order of a crash report (the console before the files), so that a console that holds its writers back must keep
    # the report out of the file. The control one-previous keeps one older log instead of nine. On Windows the control
    # log-held leaves a handle to the log open after its close.
    add_executable(test_console_log tests/console_log/main.c)
    target_link_libraries(test_console_log PRIVATE fm_core)
    fm_strict(test_console_log)
    add_test(NAME console_log COMMAND test_console_log ${CMAKE_BINARY_DIR}/console_log_test)
    add_test(NAME console_log_no-copy COMMAND test_console_log ${CMAKE_BINARY_DIR}/console_log_no_copy no-copy)
    string(CONCAT console_log_no_copy_failures "FAIL: [a-z_]+: the file has the printed lines(.|\n)*"
                  "FAIL: [a-z_]+: the file has the lines printed before the open")
    set_tests_properties(console_log_no-copy PROPERTIES PASS_REGULAR_EXPRESSION "${console_log_no_copy_failures}")
    add_test(NAME console_log_console-first
             COMMAND test_console_log ${CMAKE_BINARY_DIR}/console_log_console_first console-first)
    set_tests_properties(console_log_console-first PROPERTIES PASS_REGULAR_EXPRESSION
                         "FAIL: crash, held console: the file has the printed lines and the report while the console")
    add_test(NAME console_log_one-previous
             COMMAND test_console_log ${CMAKE_BINARY_DIR}/console_log_one_previous one-previous)
    set_tests_properties(console_log_one-previous PROPERTIES PASS_REGULAR_EXPRESSION
                         "FAIL: history: final-mutiny-previous-2.log is the log of")
    if(WIN32)
        add_test(NAME console_log_log-held
                 COMMAND test_console_log ${CMAKE_BINARY_DIR}/console_log_log_held log-held)
        set_tests_properties(console_log_log-held PROPERTIES PASS_REGULAR_EXPRESSION
                             "FAIL: no console: once closed, the log can be opened again")
    endif()

    # A Reset starts the program again with the same command line (tests/restart/check.py says what it checks): no ROM,
    # no window. The controls are a Reset that starts nothing and, on Windows, Turnbuckle Dive's _execv, which takes an
    # argument with a space apart.
    if(Python3_FOUND)
        add_executable(test_restart tests/restart/main.c)
        target_link_libraries(test_restart PRIVATE fm_core)
        fm_strict(test_restart)
        set(restart_check ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/restart/check.py
                          $<TARGET_FILE:test_restart>)
        add_test(NAME restart COMMAND ${restart_check})
        add_test(NAME restart_no-restart COMMAND ${restart_check} no-restart)
        set_tests_properties(restart_no-restart PROPERTIES PASS_REGULAR_EXPRESSION "FAIL: two Resets make three starts")
        if(WIN32)
            add_test(NAME restart_unquoted COMMAND ${restart_check} unquoted)
            set_tests_properties(restart_unquoted PROPERTIES PASS_REGULAR_EXPRESSION
                                 "FAIL: every start has the arguments of the first")
        endif()
    endif()

    # The port's Nintendo and sound functions without game code (tests/game_sdk/main.c says what it checks): no ROM
    # needed. Each of its controls plants a fault, which the test must report or the port must stop at.
    add_executable(game_sdk tests/game_sdk/main.c)
    target_link_libraries(game_sdk PRIVATE fm_core)
    fm_strict(game_sdk)
    add_test(NAME game_sdk COMMAND game_sdk)
    function(fm_control program control message)
        add_test(NAME ${program}_${control} COMMAND ${program} ${control})
        set_tests_properties(${program}_${control} PROPERTIES SKIP_RETURN_CODE 77 PASS_REGULAR_EXPRESSION "${message}")
    endfunction()
    fm_control(game_sdk swap "FAIL: the messages come out in the order they went in")
    fm_control(game_sdk deadlock "stopped: every game thread waits .* main thread \\(id 6\\) waits to receive")
    fm_control(game_sdk no-queue "stopped: func_80036E00 \\(osSendMesg\\): queue .* was never created")
    fm_control(game_sdk endless "FAIL: the song ended")
    fm_control(game_sdk short "FAIL: a song stopped with speed 3 plays for 3 more retraces")
    fm_control(game_sdk classes "FAIL: stopping the songs leaves the effects")
    fm_control(game_sdk started "FAIL: a song stopped before the player's next tick ends at that tick")
    fm_control(game_sdk dropped "stopped: a game thread has waited for 600 retraces in a row")
    fm_control(game_sdk idle "FAIL: a random number for every second retrace")
    fm_control(game_sdk stick "FAIL: the hook's buttons and stick")
    fm_control(game_sdk no-pak "FAIL: a controller with a Rumble Pak")
    fm_control(game_sdk kept "FAIL: a controller taken out stops its motor")
    fm_control(game_sdk unheld "FAIL: a hold stops the motors")
    fm_control(game_sdk songs-free "FAIL: a screen's request waits while the songs are held")
    fm_control(game_sdk song-hold "FAIL: a screen's request waits while the songs are held")
    fm_control(game_sdk anim-hook "FAIL: the hook hears of the animation")
    fm_control(game_sdk scene-choosing "FAIL: the two hooks around the scene's choice")
    fm_control(sound_bank flip "FAIL: the checksum of the decoded samples")
    fm_control(sound_bank tune "FAIL: the tunes")
    fm_control(sound_synth no-loop "FAIL: loop")
    fm_control(sound_synth pitch "FAIL: pitch 2.0")
    fm_control(sound_synth late "FAIL: tick: ")
    fm_control(sound_synth pan "FAIL: pan 0")
    fm_control(sound_synth steps "FAIL: fall")
    fm_control(sound_test_voice every-draw "FAIL: an unchanged Sound Test sent updates")
    fm_control(sound_test_voice no-tune "FAIL: the recorded note")

    # The game's libmus calls from a recording of the original (Project64), played on the port's music player
    # (tests/music/replay.c): a development tool for tools/sound_compare.py, not a test (the recordings stay outside the
    # repository).
    add_executable(music_replay tests/music/replay.c)
    target_link_libraries(music_replay PRIVATE fm_core)
    fm_strict(music_replay)
    set(music_replay_sound "")
    if(EXISTS ${CMAKE_SOURCE_DIR}/src/audio/sound.c)
        # With the synthesizer (src/audio/sound.c): --sound WAV makes the recording's sound on it too, and the test
        # compares it with the recording's.
        target_compile_definitions(music_replay PRIVATE FM_MUSIC_REPLAY_SOUND)
        set(music_replay_sound --sound)
    endif()
    # With FM_SOUND_RECORDING set to such a recording's folder, the player must give the original's answers and
    # synthesizer calls (tests/music/replay_test.py); without it the test is skipped. Its control writes one pitch off.
    if(Python3_FOUND)
        add_test(NAME music_replay COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/music/replay_test.py
                 $<TARGET_FILE:music_replay> ${music_replay_sound})
        set_tests_properties(music_replay PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME music_replay_detects_pitch COMMAND ${Python3_EXECUTABLE}
                 ${CMAKE_SOURCE_DIR}/tests/music/replay_test.py $<TARGET_FILE:music_replay> --fault pitch)
        set_tests_properties(music_replay_detects_pitch PROPERTIES SKIP_RETURN_CODE 77
                             PASS_REGULAR_EXPRESSION "FAIL: the player differs from the original")
    endif()

    # The clock that paces the match in its window (tests/retrace_clock/main.c says what it checks), with a time of the
    # test's own. Each control plants a fault, which the test must report.
    add_executable(retrace_clock tests/retrace_clock/main.c)
    target_link_libraries(retrace_clock PRIVATE fm_core)
    fm_strict(retrace_clock)
    add_test(NAME retrace_clock COMMAND retrace_clock)
    fm_control(retrace_clock no-wait "FAIL: 60 retraces a second on a display of 60 Hz: 120")
    fm_control(retrace_clock drift "FAIL: 60 retraces a second on a display of 60 Hz: 40")
    fm_control(retrace_clock catch-up "FAIL: no rush after a stop of ten seconds: 400")
    fm_control(retrace_clock not-slow "FAIL: 30 retraces a second in slow motion 2: 60")

    # The Match Inspector's reader of the game's men (tests/man_records/main.c says what it checks), on records of the
    # test's own: it is compiled alone, with the game's variables and the functions it calls given by the test
    # (tests/man_records/fake_game.c). Each control plants a fault in the test's records, which the test must report.
    add_executable(man_records tests/man_records/main.c tests/man_records/fake_game.c src/dev/man_records.c)
    target_include_directories(man_records PRIVATE src)
    fm_strict(man_records)
    add_test(NAME man_records COMMAND man_records)
    fm_control(man_records shifted "FAIL: man 2's health")
    fm_control(man_records stale "FAIL: outside a match every place is empty")
    fm_control(man_records wrong-costume "FAIL: man 0's name")
    # What the Player Console hears of the men (tests/man_events/main.c says what it checks), built in the same way.
    add_executable(man_events tests/man_events/main.c tests/man_records/fake_game.c src/dev/man_records.c)
    target_include_directories(man_events PRIVATE src tests/man_records)
    fm_strict(man_events)
    add_test(NAME man_events COMMAND man_events)
    fm_control(man_events previous "FAIL: man 1's animation start")
    fm_control(man_events stale "FAIL: outside a match nothing is logged")

    # The capture of single frames (tests/frame_capture/main.c says what it checks) on display lists of the test's own,
    # into a folder of the build folder: a list that is whole, the control, and broken ones that it must refuse. It
    # takes a moment; the time limit stops a capture that writes without end before it fills the disk.
    add_executable(frame_capture tests/frame_capture/main.c src/dev/frame_capture.c)
    target_link_libraries(frame_capture PRIVATE fm_core)
    fm_strict(frame_capture)
    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/frame_capture_test)
    add_test(NAME frame_capture COMMAND frame_capture ${CMAKE_BINARY_DIR}/frame_capture_test)
    set_tests_properties(frame_capture PROPERTIES TIMEOUT 30)

    # The handle table (src/slots.c), the filling of the game's variables on a small map of the test's own
    # (src/game_vars_fill.c, src/overlay.c), and the tool that writes the game's map as C (tools/game_vars.py). None
    # needs a ROM or game code. Each control is one fault, which must stop the program or the tool with its message.
    add_executable(slots tests/slots/main.c)
    add_executable(game_vars_fill tests/game_vars/fill.c)
    # The game's heap (src/game_heap.c) needs neither as well. Only the asan build can see its controls' faults.
    add_executable(game_heap tests/game_heap/main.c)
    foreach(test slots game_vars_fill game_heap)
        target_link_libraries(${test} PRIVATE fm_core)
        fm_strict(${test})
        add_test(NAME ${test} COMMAND ${test})
    endforeach()
    if(FM_SANITIZE)
        foreach(control "exact|the drawing may read the zeros that follow a picture"
                        "left-open|after the drawing the read past a picture is reported again")
            string(REPLACE "|" ";" control "${control}")
            list(GET control 0 name)
            list(GET control 1 message)
            add_test(NAME game_heap_${name} COMMAND game_heap ${name})
            set_tests_properties(game_heap_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL: ${message}")
        endforeach()
    endif()
    foreach(control
            "slots|never-issued|handle 0x51000003 was never issued"
            "slots|small-number|handle 0x3 was never issued"
            "slots|n64-address|handle 0x80123456 was never issued"
            "slots|full|the handle table is full: all 0x100000 handles are in use"
            "game_vars_fill|no-object|table\\+0x4 holds the address 0x80040074, where .* has no object"
            "game_vars_fill|padding|table\\+0x4 holds the address 0x80150007, where .* has no object"
            "game_vars_fill|no-function|table\\+0x10 holds the function 0x80001004, which .* does not list"
            "game_vars_fill|no-functions|table\\+0x10 holds the function 0x80002000, but this program has no table"
            "game_vars_fill|number-is-address|table\\+0x20 holds the address 0x80700000, where .* has no object"
            "game_vars_fill|segment|list\\+0x8: a display list sets a segment"
            "game_vars_fill|small-object|wrong for table: its parts are larger than the object"
            "game_vars_fill|small-n64-object|wrong for table: its parts are larger than the object"
            "game_vars_fill|uncovered|wrong for rows: its parts do not cover the object"
            "game_vars_fill|long-field|wrong for table: a field is outside its row"
            "game_vars_fill|huge-count|wrong for table: its parts are larger than the object"
            "game_vars_fill|unknown-code|wrong for values: a field has an unknown code"
            "game_vars_fill|overlap|wrong for table: it lies over the object before it"
            "game_vars_fill|outside-section|wrong for raw: it is not inside its section"
            "game_vars_fill|two-sections|the address 0x80150014 lies in rows and in rows, which are not in memory"
            "game_vars_fill|not-in-memory|table\\+0x8 holds the address 0x80150014, where .* has no object"
            "game_vars_fill|overlay2|the overlay at ROM address 0x81210 is not in this program"
            "game_vars_fill|overlay-row|row of the overlay table does not agree with the map")
        string(REGEX MATCH "^([^|]+)\\|([^|]+)\\|(.+)$" match "${control}")
        add_test(NAME ${CMAKE_MATCH_1}_${CMAKE_MATCH_2} COMMAND ${CMAKE_MATCH_1} ${CMAKE_MATCH_2})
        set_tests_properties(${CMAKE_MATCH_1}_${CMAKE_MATCH_2} PROPERTIES PASS_REGULAR_EXPRESSION "${CMAKE_MATCH_3}")
    endforeach()
    if(Python3_FOUND)
        add_test(NAME game_vars_tool
            COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/game_vars/test_tool.py
                    ${PROJECT_SOURCE_DIR}/tools/game_vars.py)
        # The comparison with the original game (tools/n64_compare.py), on files that the test makes itself in a folder
        # of the build folder.
        add_test(NAME n64_compare COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/n64_compare/test.py
                                          ${PROJECT_SOURCE_DIR}/tools/n64_compare.py ${CMAKE_BINARY_DIR}/n64_compare)
    endif()

    if(TARGET fm_match)
        # The game's variables after the match program has filled them from the player's ROM. game_vars:
        # tests/game_vars/check.py reads the ROM on its own and compares every byte. game_vars_reload: overlay 4 loaded
        # again, as for a second match (tests/game_vars/main.c). Each control plants one fault, which must be reported.
        # The program links every game file of the match, so it is also the test that nothing is missing.
        add_executable(game_vars_check tests/game_vars/main.c)
        target_link_libraries(game_vars_check PRIVATE fm_match)
        fm_strict(game_vars_check)
        set(check ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/game_vars/check.py
                  --program $<TARGET_FILE:game_vars_check> --map ${FM_DECOMP_DIR}/port/game_vars.tsv
                  --or-rom ${FM_DECOMP_DIR}/baserom.z64)
        # check.py finds each variable through the program's symbols, which it reads with nm. A Windows program keeps
        # them in its .pdb, which nm does not read, so these five run where the program is an ELF file.
        if(NOT WIN32)
            add_test(NAME game_vars COMMAND ${check})
            add_test(NAME game_vars_unturned COMMAND ${check} --fault unturned)
            add_test(NAME game_vars_moved COMMAND ${check} --fault moved)
            add_test(NAME game_vars_function COMMAND ${check} --fault function)
            add_test(NAME game_vars_small COMMAND ${check} --fault small)
            set_tests_properties(game_vars PROPERTIES SKIP_RETURN_CODE 77)
            set_tests_properties(game_vars_unturned PROPERTIES SKIP_RETURN_CODE 77
                PASS_REGULAR_EXPRESSION "-byte value is .*\nFAIL: 1 differences")
            set_tests_properties(game_vars_moved PROPERTIES SKIP_RETURN_CODE 77
                PASS_REGULAR_EXPRESSION "address leads to .*\nFAIL: 1 differences")
            set_tests_properties(game_vars_function PROPERTIES SKIP_RETURN_CODE 77
                PASS_REGULAR_EXPRESSION "function leads to .*, the ROM has .*\nFAIL: 1 differences")
            set_tests_properties(game_vars_small PROPERTIES SKIP_RETURN_CODE 77
                PASS_REGULAR_EXPRESSION "the variable has .* bytes, the map says .*\nFAIL: 1 differences")
        endif()
        add_test(NAME game_vars_reload COMMAND game_vars_check reload)
        add_test(NAME game_vars_reload_no-load COMMAND game_vars_check reload "" no-load)
        add_test(NAME game_vars_reload_dirty COMMAND game_vars_check reload "" dirty)
        add_test(NAME game_vars_reload_main-too COMMAND game_vars_check reload "" main-too)
        set_tests_properties(game_vars_reload PROPERTIES SKIP_RETURN_CODE 77)
        set_tests_properties(game_vars_reload_no-load PROPERTIES SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "is not as after the first load")
        set_tests_properties(game_vars_reload_dirty PROPERTIES SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "is not as after the first load\nFAIL: 1 objects")
        set_tests_properties(game_vars_reload_main-too PROPERTIES SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "is not as the match left it")
    endif()

    # The debugging tools: the crash report, the resource log, gdb's line for a man, and a planted read past a table.
    include(tests/debug_kit/tests.cmake)

    # Matches without the menus, with and without a window.
    include(tests/dev_match/tests.cmake)

    # The developer boot, from the main loop.
    include(tests/dev_boot/tests.cmake)

    # The flash save's bytes in the N64's order, under the boot's game files.
    if(TARGET fm_boot_game)
        include(tests/save_order/tests.cmake)
    endif()

    # The program itself, started with a ROM that does not exist: it must start and say so. CI runs it, with no ROM.
    # --headless: the player's launch would also show the message in a message box, which nobody would close here.
    add_test(NAME rom_missing COMMAND final-mutiny ${CMAKE_BINARY_DIR}/no-rom-here.z64 --headless)
    set_tests_properties(rom_missing PROPERTIES PASS_REGULAR_EXPRESSION "no-rom-here\\.z64: file not found")

    # The decompilation's kept lists of game files against the lists its tool works out now (cmake/game_files.cmake):
    # CI and the releases have no ROM and compile the kept lists, so one out of date would give them another program.
    # Added only where the tool ran. The control compares a kept list with a copy that lacks its first file.
    get_property(fm_lists_checked GLOBAL PROPERTY FM_GAME_FILES_CHECKED)
    foreach(entry IN LISTS fm_lists_checked)
        string(REPLACE "|" ";" entry "${entry}")
        list(GET entry 0 list_set)
        list(GET entry 1 kept_list)
        list(GET entry 2 tool_list)
        add_test(NAME game_files_kept_${list_set} COMMAND ${CMAKE_COMMAND} -E compare_files ${kept_list} ${tool_list})
    endforeach()
    if(fm_lists_checked)
        list(GET fm_lists_checked 0 entry)
        string(REPLACE "|" ";" entry "${entry}")
        list(GET entry 1 kept_list)
    endif()
    if(fm_lists_checked AND EXISTS ${kept_list})
        file(STRINGS ${kept_list} shortened_list ENCODING UTF-8)
        list(REMOVE_AT shortened_list 0)
        list(JOIN shortened_list "\n" shortened_text)
        set(shortened_file ${FM_GAME_FILES_DIR}/kept_list_shortened.txt)
        file(WRITE ${shortened_file} "${shortened_text}\n")
        add_test(NAME game_files_kept_detects_change
                 COMMAND ${CMAKE_COMMAND} -E compare_files ${kept_list} ${shortened_file})
        set_tests_properties(game_files_kept_detects_change PROPERTIES WILL_FAIL ON)
    endif()

    if(FM_GAME_CODE)
        # The game's ROM loader on the user's ROM (tests/rom_loader/main.c says what it checks). It needs the ROM, so
        # it is built only with game code, and CTest reports it as skipped when it finds no ROM (exit code 77).
        add_executable(rom_loader tests/rom_loader/main.c)
        target_link_libraries(rom_loader PRIVATE fm_resources)
        fm_strict(rom_loader)
        add_test(NAME rom_loader COMMAND rom_loader)
        set_tests_properties(rom_loader PROPERTIES SKIP_RETURN_CODE 77)
        # The same test with one byte of resource 0x1EF, a compressed one, changed after it is loaded: it must fail on
        # the digest, which shows that rom_loader's comparison really looks at the bytes of the resources.
        add_test(NAME rom_loader_detects_change COMMAND rom_loader --flip 0x1EF)
        # The splash screen's cube faces, made from Kane's masks in the user's ROM (tests/splash_faces/main.c says what
        # it checks). The controls expect other hues, and the old layout with the mask unstretched in the middle, so
        # both must fail. Skipped (77) without the ROM.
        add_executable(test_splash_faces tests/splash_faces/main.c src/splash_faces.c)
        target_link_libraries(test_splash_faces PRIVATE fm_resources $<$<PLATFORM_ID:Linux>:m>)
        fm_strict(test_splash_faces)
        add_test(NAME splash_faces COMMAND test_splash_faces)
        add_test(NAME splash_faces_shifted COMMAND test_splash_faces shifted)
        add_test(NAME splash_faces_centred COMMAND test_splash_faces centred)
        set_tests_properties(splash_faces splash_faces_shifted splash_faces_centred PROPERTIES SKIP_RETURN_CODE 77)
        set_tests_properties(splash_faces_shifted PROPERTIES PASS_REGULAR_EXPRESSION "FAIL: face 1 \\(blue side\\)")
        set_tests_properties(splash_faces_centred PROPERTIES PASS_REGULAR_EXPRESSION "FAIL: face 0 \\(red side\\), texel")
        set_tests_properties(rom_loader_detects_change PROPERTIES
            SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "FAIL: the digest of the 19458 resources of .* is [0-9a-f]+, expected")

        # The names and entrance songs of the game's wrestlers (src/dev/roster.c; tests/roster/main.c says what it
        # checks). Two of the game's functions are not in fm_game: the one that src/dev/roster.c calls, and the search
        # of the entrants that the control entrant-zero uses in its place. Skipped (77) without the ROM.
        add_library(roster_game OBJECT ${FM_DECOMP_DIR}/src/main/func_8000AE78.c
                                       ${FM_DECOMP_DIR}/src/main/func_8000A690.c)
        fm_game_code(roster_game)
        add_executable(test_roster tests/roster/main.c src/dev/roster.c $<TARGET_OBJECTS:roster_game>)
        target_link_libraries(test_roster PRIVATE fm_resources)
        fm_strict(test_roster)
        add_test(NAME roster COMMAND test_roster)
        set_tests_properties(roster PROPERTIES SKIP_RETURN_CODE 77)
        foreach(control "shifted|the names' checksum"
                        "rom-first|a renamed wrestler has his new name"
                        "entrant-zero|a wrestler who is not an entrant took entrant 0's name")
            string(REPLACE "|" ";" control "${control}")
            list(GET control 0 name)
            list(GET control 1 message)
            add_test(NAME roster_${name} COMMAND test_roster ${name})
            set_tests_properties(roster_${name} PROPERTIES SKIP_RETURN_CODE 77
                                 PASS_REGULAR_EXPRESSION "FAIL: ${message}")
        endforeach()

        # The draw switches (tests/draw_switches/main.c says what it checks), on a scene of the test's own and with the
        # game's variables given by the test: no ROM needed. Each control plants a fault, which the test must report.
        add_executable(test_draw_switches tests/draw_switches/main.c $<TARGET_OBJECTS:fm_draw_switches>)
        fm_game_code(test_draw_switches)
        target_include_directories(test_draw_switches PRIVATE src)
        target_compile_options(test_draw_switches PRIVATE ${FM_GAME_WARNINGS})
        add_test(NAME draw_switches COMMAND test_draw_switches)
        foreach(control "fault|a node changed while hidden" "other|group 0 hides its own nodes only"
                        "keep|every node has its group back"
                        "no-empty|with nothing left to draw, the frame draws one empty chain")
            string(REPLACE "|" ";" control "${control}")
            list(GET control 0 name)
            list(GET control 1 message)
            add_test(NAME draw_switches_detects_${name} COMMAND test_draw_switches ${name})
            set_tests_properties(draw_switches_detects_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL: ${message}")
        endforeach()

        # The resources' byte order (src/res_convert.c).
        include(tests/res_convert/tests.cmake)

        # The same functions under the game's own code (tests/game_sdk/frame.c says what it checks): the render thread
        # and what it calls, the animation streams, the songs and the controllers.
        set(FM_SDK_TEST_FILES
            bcopy bzero func_80000590 func_800005E0 func_80000620 func_8000071C func_80000F8C func_80001340
            func_800018E0 func_80001918 func_80001A04 func_800024F8 func_800025B0 func_80002730 func_800028B4
            func_80002BB4 func_80002DE4 func_80002FA4 func_80003050 func_80003094 func_800030F4 func_80003138
            func_80003420 func_800036DC func_80003754 func_800037BC func_800037EC func_8000390C func_80003944
            func_800039BC func_80003A38 func_8000567C func_800056C0 func_80005818 func_80005BD8 func_80005C54
            func_80005D34 func_80005D64 func_80005DA4 func_80010BD8 func_80011340 func_80011B68 func_80011BAC
            func_80011D64 func_80011EE0 func_80012A8C func_80012B24 func_80017C64 func_800181F4 func_80038880
            work_block_alloc)
        list(TRANSFORM FM_SDK_TEST_FILES REPLACE "(.+)" "${FM_DECOMP_DIR}/src/main/\\1.c")
        add_library(game_sdk_frame_game OBJECT ${FM_SDK_TEST_FILES})
        fm_game_code(game_sdk_frame_game)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            # Clang warns about each call of a function that was declared without its parameters. The game's C has many,
            # and the decompilation's tools/port_calls.py checks them.
            fm_game_options(game_sdk_frame_game -Wno-unknown-warning-option -Wno-deprecated-non-prototype)
        endif()
        add_library(game_sdk_frame_test OBJECT tests/game_sdk/frame_game.c)
        fm_game_code(game_sdk_frame_test)
        target_include_directories(game_sdk_frame_test PRIVATE src)
        target_compile_options(game_sdk_frame_test PRIVATE ${FM_GAME_WARNINGS})
        add_executable(game_sdk_frame tests/game_sdk/frame.c
            $<TARGET_OBJECTS:game_sdk_frame_game> $<TARGET_OBJECTS:game_sdk_frame_test>)
        target_link_libraries(game_sdk_frame PRIVATE fm_resources)
        fm_strict(game_sdk_frame)
        add_test(NAME game_sdk_frame COMMAND game_sdk_frame)
        set_tests_properties(game_sdk_frame PROPERTIES SKIP_RETURN_CODE 77)
        fm_control(game_sdk_frame lost-done "stopped: a game thread has waited for 600 retraces in a row")
        fm_control(game_sdk_frame no-task-queue "stopped: func_80036E00 .osSendMesg.: queue .* was never created")
        fm_control(game_sdk_frame flip "FAIL: each piece of the stream")
        fm_control(game_sdk_frame song-plays-on "FAIL: the second song starts")
        fm_control(game_sdk_frame no-rumble-pak "FAIL: the game finds the Rumble Pak")
    endif()
endif()

if(FM_BUILD_HELLO)
    # Visual Studio's 32-bit compiler would only fail after vcpkg has spent minutes building 64-bit libraries, so stop
    # at once if it is the one in use.
    if(MSVC AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "This is Visual Studio's 32-bit compiler. Delete the build folder, open the "
                            "\"x64 Native Tools Command Prompt\" of Visual Studio and configure again.")
    endif()
    include(cmake/libultraship.cmake)

    # What the programs that open a LibUltraShip window share: its start-up (src/context.cpp), whether OpenGL can draw
    # here (src/opengl_check.cpp), the game picture's size, matrices and read-back (src/frame.cpp), the F1 menu bar
    # (src/debug.cpp), its graphics settings (src/graphics_settings.cpp) and its log level (src/log_level.cpp), the
    # pictures between the game's frames for 60 a second (src/frame_blend.cpp), one picture from a frame's graphics
    # tasks (src/frame_chain.cpp), a port of its own for each game pad and the pads' rumble (src/pad_ports.cpp), the
    # window of the developer match (src/dev/match_window.cpp), its Match Inspector (src/dev/match_inspector.cpp), its
    # Player Console (src/dev/player_console.cpp), its Sound Test (src/dev/sound_test.cpp) and the boot's splash screen
    # (src/splash.cpp), which CI compiles here too.
    # PUBLIC: what links fm_window also gets LibUltraShip and these settings. LibUltraShip keeps its GBI choice private;
    # code that builds display lists must use the same one. Its headers include <windows.h> on Windows, whose min and
    # max macros would break std::min and std::max. f3d_o2r: the programs open f3d.o2r, LibUltraShip's shaders, when they
    # start.
    add_library(fm_window STATIC src/context.cpp src/frame.cpp src/opengl_check.cpp src/debug.cpp
                                 src/graphics_settings.cpp src/log_level.cpp src/frame_blend.cpp
                                 src/frame_chain.cpp src/pad_ports.cpp
                                 src/dev/match_window.cpp src/dev/match_inspector.cpp
                                 src/dev/player_console.cpp src/dev/sound_test.cpp
                                 src/splash.cpp
                                 src/audio/sound_output.cpp)
    target_link_libraries(fm_window PUBLIC libultraship PRIVATE fm_core)
    target_include_directories(fm_window PUBLIC src)
    target_compile_definitions(fm_window PUBLIC F3DEX_GBI_2 $<$<PLATFORM_ID:Windows>:NOMINMAX>)
    fm_strict(fm_window)
    add_dependencies(fm_window f3d_o2r)
    # SDL_GameControllerDB's list of game pads, which the programs give SDL when they start (src/context.cpp), and its
    # licence (zlib), beside the programs as f3d.o2r is. lib/SDL_GameControllerDB holds the list as of commit
    # f510b74438d08d7dd55ed06673f473bd1cc28b85 of github.com/mdqinc/SDL_GameControllerDB; to update it, replace the two
    # files with those of a newer commit and change the commit here.
    configure_file(lib/SDL_GameControllerDB/gamecontrollerdb.txt ${CMAKE_BINARY_DIR}/gamecontrollerdb.txt COPYONLY)
    configure_file(lib/SDL_GameControllerDB/LICENSE ${CMAKE_BINARY_DIR}/gamecontrollerdb.LICENSE.txt COPYONLY)

    if(TARGET fm_match)
        # The developer match plays in a window too.
        target_link_libraries(final-mutiny-match PRIVATE fm_window)
        target_compile_definitions(final-mutiny-match PRIVATE FM_WINDOW)
    endif()
    if(TARGET fm_boot_game)
        # And the whole game runs in one. With no developer option it is the player's launch (src/first_launch.h): the
        # game from its archive, which the first launch writes from the player's ROM.
        target_sources(final-mutiny PRIVATE src/first_launch.cpp)
        # The Sound Player in F1's Enhancements menu (src/dev/sound_player.h), in final-mutiny only: two of the game's
        # sound functions it calls (func_80017444, func_8001747C) are in the whole game's files, not the match's. Its
        # calls into the game (src/dev/sound_player_game.c) are compiled with the game's settings.
        add_library(fm_sound_player_game OBJECT src/dev/sound_player_game.c)
        fm_game_code(fm_sound_player_game)
        target_include_directories(fm_sound_player_game PRIVATE src)
        target_compile_options(fm_sound_player_game PRIVATE ${FM_GAME_WARNINGS})
        target_sources(final-mutiny PRIVATE src/dev/sound_player.cpp $<TARGET_OBJECTS:fm_sound_player_game>)
        target_link_libraries(final-mutiny PRIVATE fm_window)
        target_compile_definitions(final-mutiny PRIVATE FM_WINDOW FM_PLAYER_LAUNCH)
        # The release job greps this line (.github/workflows/release.yml), to be sure its program is the whole game.
        message(STATUS "Game code: final-mutiny is the player's program, with the whole game (${fm_boot_count} game "
                       "files)")
        if(BUILD_TESTING AND Python3_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
            include(tests/sound_player/tests.cmake)
            include(tests/sound_test/tests.cmake)
        endif()
        if(BUILD_TESTING AND Python3_FOUND)
            # The player's launch (tests/first_launch/check.py says what it checks): no ROM, the first launch, the next,
            # archives that cannot be used, a folder that cannot be written to, a ROM that is not the supported one, and
            # the game in its window with every file in its folder and what it printed in its console log, a new
            # version, Steam's SIGTERM, another current folder, a read-only program folder and the AppImage in a
            # read-only folder with the ROM beside it.
            # Skipped (77) without the ROM or off Linux. Each control plants a fault that its step must find.
            set(first_launch_check ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/first_launch/check.py
                                   $<TARGET_FILE:final-mutiny>)
            add_test(NAME first_launch
                     COMMAND ${first_launch_check} ${CMAKE_BINARY_DIR}/first_launch_home ${FM_DECOMP_DIR}/baserom.z64)
            set_tests_properties(first_launch PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
            foreach(control console-log:the.game.in.its.window..its.console.log.holds sigterm-unhandled:SIGTERM
                            dev-boot:no..SHIP_HOME,.started.from ship-home:the.program.in.a
                            appimage-unset:the.AppImage.in.a.folder.it.cannot.write.to,.the.ROM.beside.it..found.there
                            log-level-wrong-name:gLogLevel.3)
                string(REPLACE ":" ";" control ${control})
                list(GET control 0 name)
                list(GET control 1 message)
                add_test(NAME first_launch_${name}
                         COMMAND ${first_launch_check} ${CMAKE_BINARY_DIR}/first_launch_${name}
                                 ${FM_DECOMP_DIR}/baserom.z64 ${name})
                set_tests_properties(first_launch_${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600
                                     PASS_REGULAR_EXPRESSION "FAIL: ${message}")
            endforeach()
        endif()
    endif()

    if(FM_GAME_CODE)
        # The game's archive (src/archive.h): --extract writes it from the ROM with libzip, the library LibUltraShip
        # reads .o2r files with, and the game's LZSS; --archive runs from it, read through LibUltraShip. The programs
        # with the game's loader take the two options: final-mutiny-match, and final-mutiny when it is the whole game
        # (where the boot cannot be built, final-mutiny only checks the ROM and has no game code to unpack with).
        find_package(libzip REQUIRED)
        set(fm_archive_programs final-mutiny-match)
        if(TARGET fm_boot_game)
            list(APPEND fm_archive_programs final-mutiny)
        endif()
        foreach(program ${fm_archive_programs})
            target_sources(${program} PRIVATE src/archive_write.c src/archive_read.cpp)
            target_link_libraries(${program} PRIVATE libultraship libzip::zip)
            target_compile_definitions(${program} PRIVATE FM_ARCHIVE)
        endforeach()
    endif()

    add_executable(hello hello/main.cpp)
    target_link_libraries(hello PRIVATE fm_window)
    fm_strict(hello)

    if(BUILD_TESTING)
        # The game pads and the keyboard on the controller ports, their default mappings and their rumble
        # (src/pad_ports.h, src/context.cpp, the Rumble Pak of src/game_sdk.c), checked with SDL's virtual pads: no real
        # pad needed (tests/pad_ports/main.cpp says what it checks). pad_ports needs no window; pad_ports_window opens
        # one with SDL's offscreen driver, and is skipped where there is no screen. Each control plants a fault, which
        # the test must report. The window tests keep their settings file, pad_ports.cfg.json, to themselves; in the
        # asan preset they run without LeakSanitizer, as the viewer's do: the graphics driver keeps a few blocks.
        add_executable(test_pad_ports tests/pad_ports/main.cpp)
        target_link_libraries(test_pad_ports PRIVATE fm_window fm_core)
        fm_strict(test_pad_ports)
        add_test(NAME pad_ports COMMAND test_pad_ports)
        add_test(NAME pad_ports_unrouted COMMAND test_pad_ports unrouted)
        set_tests_properties(pad_ports_unrouted PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: two pads: controller 2 reads the second pad only")
        add_test(NAME pad_ports_window COMMAND test_pad_ports window)
        add_test(NAME pad_ports_window_old-file COMMAND test_pad_ports window old-file)
        add_test(NAME pad_ports_window_wrong-port COMMAND test_pad_ports window wrong-port)
        add_test(NAME pad_ports_window_lus-file COMMAND test_pad_ports window lus-file)
        add_test(NAME pad_ports_window_kept COMMAND test_pad_ports window kept)
        add_test(NAME pad_ports_window_kept-old COMMAND test_pad_ports window kept kept-old)
        set_tests_properties(pad_ports_window_old-file PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: the keyboard's defaults: X gives 8000")
        set_tests_properties(pad_ports_window_wrong-port PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: the rumble of controller 2 reaches its pad only")
        set_tests_properties(pad_ports_window_kept-old PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: the user's own mapping is kept")
        set_tests_properties(pad_ports_window pad_ports_window_old-file pad_ports_window_wrong-port
                             pad_ports_window_lus-file pad_ports_window_kept pad_ports_window_kept-old PROPERTIES
            SKIP_RETURN_CODE 77 RESOURCE_LOCK pad_ports_window
            ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;ASAN_OPTIONS=detect_leaks=0")

        # The tests' silence (tests/sound_backend/main.cpp says what it checks): with SDL_AUDIO_DRIVER set, the sound
        # goes through LibUltraShip's SDL player, on Windows too, and the settings file keeps the player it named. In a
        # window of SDL's offscreen driver, skipped where there is no screen; with a settings file of its own,
        # sound_backend.cfg.json. Each control plants a fault, which the test must report.
        add_executable(test_sound_backend tests/sound_backend/main.cpp)
        target_link_libraries(test_sound_backend PRIVATE fm_window)
        fm_strict(test_sound_backend)
        add_test(NAME sound_backend COMMAND test_sound_backend)
        add_test(NAME sound_backend_no-player COMMAND test_sound_backend no-player)
        add_test(NAME sound_backend_null-player COMMAND test_sound_backend null-player)
        add_test(NAME sound_backend_saved COMMAND test_sound_backend saved)
        set_tests_properties(sound_backend_null-player PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: the sound goes through LibUltraShip's SDL player")
        set_tests_properties(sound_backend_saved PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: the settings file still names wasapi: it names sdl")
        set_tests_properties(sound_backend sound_backend_no-player sound_backend_null-player sound_backend_saved
                             PROPERTIES SKIP_RETURN_CODE 77 RESOURCE_LOCK sound_backend
            ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;ASAN_OPTIONS=detect_leaks=0")

        # The graphics settings' values in the settings file (src/graphics_settings.h), and that no game pad button
        # opens the F1 menu bar (no file of src, FM_SOURCE_FOLDER, turns LibUltraShip's controller navigation on);
        # tests/graphics_settings/main.cpp says what it checks. graphics_settings needs no window; the window ones open
        # one with SDL's offscreen driver, with their settings file, graphics_settings.cfg.json, to themselves, and are
        # skipped where there is no screen. LUS_CVARS: LibUltraShip's own names for the settings, from its
        # cmake/cvars.cmake, which the test compares with the port's. Each control plants a fault, which the test must
        # report.
        add_executable(test_graphics_settings tests/graphics_settings/main.cpp)
        target_link_libraries(test_graphics_settings PRIVATE fm_window)
        target_compile_definitions(test_graphics_settings PRIVATE
            "LUS_CVARS=\"${CVAR_INTERNAL_RESOLUTION}\",\"${CVAR_MSAA_VALUE}\",\"${CVAR_TEXTURE_FILTER}\",\"${CVAR_VSYNC_ENABLED}\",\"${CVAR_SDL_WINDOWED_FULLSCREEN}\",\"${CVAR_IMGUI_CONTROLLER_NAV}\""
            "FM_SOURCE_FOLDER=\"${PROJECT_SOURCE_DIR}/src\"")
        fm_strict(test_graphics_settings)
        add_test(NAME graphics_settings COMMAND test_graphics_settings)
        add_test(NAME graphics_settings_unchecked COMMAND test_graphics_settings unchecked)
        add_test(NAME graphics_settings_not-put-back COMMAND test_graphics_settings not-put-back)
        add_test(NAME graphics_settings_pad-menu COMMAND test_graphics_settings pad-menu)
        add_test(NAME graphics_settings_window COMMAND test_graphics_settings window)
        add_test(NAME graphics_settings_window_test-run COMMAND test_graphics_settings window test-run)
        add_test(NAME graphics_settings_window_player-settings COMMAND test_graphics_settings window player-settings)
        set_tests_properties(graphics_settings_unchecked PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: a file's bad anti-aliasing")
        set_tests_properties(graphics_settings_not-put-back PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: a test run leaves the file's anti-aliasing as it was")
        set_tests_properties(graphics_settings_pad-menu PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: planted.cpp names gControlNav")
        set_tests_properties(graphics_settings_window_player-settings PROPERTIES
            PASS_REGULAR_EXPRESSION "FAILED: a test run's window draws with 1 sample")
        set_tests_properties(graphics_settings graphics_settings_unchecked graphics_settings_not-put-back
                             graphics_settings_pad-menu PROPERTIES RESOURCE_LOCK graphics_settings)
        set_tests_properties(graphics_settings_window graphics_settings_window_test-run
                             graphics_settings_window_player-settings PROPERTIES
            SKIP_RETURN_CODE 77 RESOURCE_LOCK graphics_settings_window
            ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;ASAN_OPTIONS=detect_leaks=0")

        # How the program finds out whether OpenGL can draw the game (src/opengl_check.h), where it cannot: no screen
        # needed (tests/opengl_check/main.cpp says what it checks).
        add_executable(test_opengl_check tests/opengl_check/main.cpp)
        target_link_libraries(test_opengl_check PRIVATE fm_window)
        fm_strict(test_opengl_check)
        add_test(NAME opengl_check COMMAND test_opengl_check)

        # The pictures between the game's frames for 60 a second (src/frame_blend.h), with frames of the test's own: no
        # screen and no ROM needed. Each control plants a fault in those frames, which the test must report.
        add_executable(frame_blend tests/frame_blend/main.cpp)
        target_link_libraries(frame_blend PRIVATE fm_window)
        fm_strict(frame_blend)
        add_test(NAME frame_blend COMMAND frame_blend)
        fm_control(frame_blend swapped "FAILED: none of the way")
        fm_control(frame_blend one-overlay "FAILED: nothing is blended after another overlay loaded")

        # One picture from a frame's graphics tasks (src/frame_chain.h), with lists of the test's own: no screen needed.
        # Each control plants a fault, which the test must report.
        add_executable(frame_chain tests/frame_chain/main.cpp)
        target_link_libraries(frame_chain PRIVATE fm_window)
        fm_strict(frame_chain)
        add_test(NAME frame_chain COMMAND frame_chain)
        fm_control(frame_chain late "FAIL: every command of every task comes once, in order")
        fm_control(frame_chain no-clear "FAIL: the next frame has its own commands only")
    endif()

    if(FM_GAME_CODE)
        # The asset viewer (docs/VIEWER.md): it draws a model, an effect sprite and a picture from the ROM with the
        # game's own functions in fm_game, so it needs game code as well as LibUltraShip, and CI, which has no game
        # code, never builds it. viewer/viewer_game.c includes the game's headers, so it gets the game's settings, like
        # src/game_check.c, plus the warnings the port's own code is held to. The viewer's other files are port code
        # with the port's strict settings. fm_resources brings the game's loader and every file in fm_game.
        # Adapted from Turnbuckle Dive's CMakeLists.txt (MIT, Copyright (c) 2026 soulsdweeb212).
        add_library(fm_viewer_game OBJECT viewer/viewer_game.c)
        fm_game_code(fm_viewer_game)
        target_compile_options(fm_viewer_game PRIVATE ${FM_GAME_WARNINGS})
        add_executable(viewer viewer/main.cpp viewer/viewer_rom.c $<TARGET_OBJECTS:fm_viewer_game>)
        target_link_libraries(viewer PRIVATE fm_window fm_resources)
        fm_strict(viewer)

        if(BUILD_TESTING)
            find_package(Python3 COMPONENTS Interpreter)
            if(Python3_FOUND)
                # The viewer's check (docs/VIEWER.md) in three tests. viewer_reference has tools/viewer_ref.py compute
                # from the user's ROM, without the game's code, what the model, the effect sprite and the picture must
                # look like, pixel by pixel, into the build folder (it holds data decoded from the game, so it is never
                # committed). viewer_check then draws them with the game's code, reads each back and compares.
                # viewer_check_detects_change gives the check a wrong reference, which it must fail: so a check that
                # passes compared what it says it did. FIXTURES: CTest runs the
                # references first, also when only a check is asked for. They need the ROM, so CTest reports them as
                # skipped when there is none (exit code 77). The viewer opens a window; it runs in the build folder,
                # where it writes its log and settings.
                add_test(NAME viewer_reference
                    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/viewer_ref.py
                            --or-rom ${FM_DECOMP_DIR}/baserom.z64 --out ${CMAKE_BINARY_DIR}/viewer_ref.json)
                set_tests_properties(viewer_reference PROPERTIES FIXTURES_SETUP viewer_reference SKIP_RETURN_CODE 77)
                add_test(NAME viewer_check COMMAND viewer --check --reference ${CMAKE_BINARY_DIR}/viewer_ref.json
                    WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
                set_tests_properties(viewer_check PROPERTIES FIXTURES_REQUIRED viewer_reference SKIP_RETURN_CODE 77)

                # The wrong reference: the same subjects, but the pixels given for the picture 0x458A (320x240) are
                # those of the picture 0x4589 (32x32; tools/viewer_ref.py --wrong-picture). The viewer draws 0x458A,
                # so its check must find the pixels different and end with exit code 2 (tools/expect_exit.py).
                add_test(NAME viewer_wrong_reference
                    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/viewer_ref.py
                            --or-rom ${FM_DECOMP_DIR}/baserom.z64 --out ${CMAKE_BINARY_DIR}/viewer_ref_wrong.json
                            --wrong-picture 0x4589)
                set_tests_properties(viewer_wrong_reference PROPERTIES
                    FIXTURES_SETUP viewer_wrong_reference SKIP_RETURN_CODE 77)
                add_test(NAME viewer_check_detects_change
                    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/expect_exit.py 2
                            "check: FAIL, picture 0x458A, .* is not drawn as the reference shows it"
                            $<TARGET_FILE:viewer> --check --reference ${CMAKE_BINARY_DIR}/viewer_ref_wrong.json
                    WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
                set_tests_properties(viewer_check_detects_change PROPERTIES
                    FIXTURES_REQUIRED viewer_wrong_reference SKIP_RETURN_CODE 77)

                # A screenshot never replaces a file that is not a picture (src/log_file.h). Without a ROM, only --check
                # ends with 77, so here the viewer's message says that the test is to be skipped.
                file(WRITE ${CMAKE_BINARY_DIR}/viewer_no_picture.txt "Not a picture.\n")
                add_test(NAME viewer_screenshot_keeps_file
                    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/expect_exit.py 1
                            "could not write .*viewer_no_picture.txt: this file is not an older one of the same kind"
                            $<TARGET_FILE:viewer> --screenshot ${CMAKE_BINARY_DIR}/viewer_no_picture.txt
                    WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
                set_tests_properties(viewer_screenshot_keeps_file PROPERTIES SKIP_REGULAR_EXPRESSION "No ROM found: ")
                if(FM_SANITIZE)
                    # In the asan preset the window's GPU driver and SDL's sound thread keep a few blocks to the end
                    # that the program cannot free (hello shows the same ones), and LeakSanitizer would report them
                    # and fail the test. So these tests run without LeakSanitizer; AddressSanitizer's memory errors
                    # and UndefinedBehaviorSanitizer still stop the viewer and fail it.
                    set_tests_properties(viewer_check viewer_check_detects_change viewer_screenshot_keeps_file PROPERTIES
                        ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
                endif()
            else()
                message(STATUS "viewer_check: not added (no Python 3, which computes its reference, was found)")
            endif()
        endif()
    endif()
endif()

if(FM_BUILD_HELLO AND FM_GAME_CODE)
    # The game's archive against the ROM (tests/archive_check/main.c says what it checks). It needs the ROM, and CTest
    # reports it as skipped without one (exit code 77). Each control damages the archive, or reads what it does not
    # hold, and the check must report it.
    add_executable(archive_check tests/archive_check/main.c src/archive_write.c src/archive_read.cpp)
    target_link_libraries(archive_check PRIVATE fm_resources libultraship libzip::zip)
    fm_strict(archive_check)
    if(BUILD_TESTING)
        add_test(NAME archive_check COMMAND archive_check)
        set_tests_properties(archive_check PROPERTIES SKIP_RETURN_CODE 77)
        fm_control(archive_check changed-byte "FAIL: the resources loaded from the archive differ")
        fm_control(archive_check damaged "FAIL: opening the archive: .* is damaged")
        fm_control(archive_check other-rom "FAIL: opening the archive: .* was written from another ROM")
        fm_control(archive_check other-format "FAIL: opening the archive: .* was written in another format")
        fm_control(archive_check missing-file "FAIL: opening the archive: .*nomercy/res/[0-9A-F]+ is missing")
        fm_control(archive_check read-inside "inside the resources' data, which the game's archive keeps as files")
        set_tests_properties(archive_check archive_check_changed-byte archive_check_damaged archive_check_other-rom
                             archive_check_other-format archive_check_missing-file archive_check_read-inside
                             PROPERTIES RESOURCE_LOCK archive_check)

        # The programs from the archive: --extract writes it into a folder of the build (the fixture's first tests);
        # route 1 of the developer boot (tests/dev_boot/route.py) then runs from it with the same checks as from the
        # ROM, and a short match of the developer match from it must write the same match log as from the ROM. The last
        # test deletes the archive and the logs, since they hold the game's data.
        if(TARGET fm_boot_game AND Python3_FOUND)
            set(archive_dir ${CMAKE_BINARY_DIR}/archive_tests)
            set(archive_file ${archive_dir}/nomercy.o2r)
            set(archive_match ${PROJECT_SOURCE_DIR}/tests/dev_match/twice.txt --matches 1)
            add_test(NAME archive_folder COMMAND ${CMAKE_COMMAND} -E make_directory ${archive_dir})
            add_test(NAME archive_extract COMMAND final-mutiny --extract ${archive_file})
            add_test(NAME archive_dev_boot_route COMMAND ${Python3_EXECUTABLE} -B
                     ${PROJECT_SOURCE_DIR}/tests/dev_boot/route.py route1 ${archive_dir}/route
                     $<TARGET_FILE:final-mutiny> --archive ${archive_file} --dev-boot 5460 --headless)
            add_test(NAME archive_dev_match COMMAND final-mutiny-match --archive ${archive_file} --dev-match --headless
                     --match-file ${archive_match} --match-log ${archive_dir}/match_archive.log)
            add_test(NAME archive_dev_match_rom COMMAND final-mutiny-match --dev-match --headless
                     --match-file ${archive_match} --match-log ${archive_dir}/match_rom.log)
            add_test(NAME archive_dev_match_same COMMAND ${Python3_EXECUTABLE} -B
                     ${PROJECT_SOURCE_DIR}/tools/match_log.py
                     ${archive_dir}/match_rom.log ${archive_dir}/match_archive.log)
            add_test(NAME archive_delete COMMAND ${CMAKE_COMMAND} -E rm -rf ${archive_dir})
            set_tests_properties(archive_folder PROPERTIES FIXTURES_SETUP archive_folder)
            set_tests_properties(archive_extract PROPERTIES
                                 FIXTURES_REQUIRED archive_folder FIXTURES_SETUP archive_file SKIP_RETURN_CODE 77)
            set_tests_properties(archive_dev_boot_route PROPERTIES
                                 FIXTURES_REQUIRED archive_file SKIP_RETURN_CODE 77 TIMEOUT 600)
            set_tests_properties(archive_dev_match PROPERTIES
                                 FIXTURES_REQUIRED archive_file FIXTURES_SETUP archive_logs SKIP_RETURN_CODE 77)
            set_tests_properties(archive_dev_match_rom PROPERTIES
                                 FIXTURES_REQUIRED archive_file FIXTURES_SETUP archive_logs SKIP_RETURN_CODE 77)
            set_tests_properties(archive_dev_match_same PROPERTIES
                                 FIXTURES_REQUIRED "archive_file;archive_logs" SKIP_RETURN_CODE 77)
            set_tests_properties(archive_delete PROPERTIES FIXTURES_CLEANUP archive_file)
        endif()
    endif()
endif()

# On Windows every program is a console program (tests/windows_subsystem/check.py): a double-click on final-mutiny.exe
# opens its console window beside the game, as in v0.0.1, and what the console shows also goes into its console log
# (src/console_log.h). Of the controls, which the check must fail, one expects a GUI final-mutiny, and the other checks a
# copy of final-mutiny.exe made a GUI program.
if(WIN32 AND BUILD_TESTING AND Python3_FOUND)
    set(fm_console_programs)
    foreach(program final-mutiny final-mutiny-match viewer hello)
        if(TARGET ${program})
            list(APPEND fm_console_programs console=$<TARGET_FILE:${program}>)
        endif()
    endforeach()
    set(fm_subsystem_check ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/windows_subsystem/check.py)
    add_test(NAME windows_subsystem COMMAND ${fm_subsystem_check} ${fm_console_programs})
    add_test(NAME windows_subsystem_wrong COMMAND ${fm_subsystem_check} gui=$<TARGET_FILE:final-mutiny>)
    add_test(NAME windows_subsystem_planted-gui
             COMMAND ${fm_subsystem_check} --plant-gui ${CMAKE_BINARY_DIR}/windows_subsystem_planted/final-mutiny.exe
                     console=$<TARGET_FILE:final-mutiny>)
    set_tests_properties(windows_subsystem_wrong windows_subsystem_planted-gui PROPERTIES
                         PASS_REGULAR_EXPRESSION "FAIL: .*final-mutiny")
endif()

# On Windows every program gets packaging/windows.manifest, which makes UTF-8 its code page (the file says why).
if(WIN32)
    get_directory_property(fm_targets BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS fm_targets)
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "EXECUTABLE")
            target_sources(${target} PRIVATE ${PROJECT_SOURCE_DIR}/packaging/windows.manifest)
        endif()
    endforeach()
endif()

# Every test in this file fails when its output holds a report of AddressSanitizer, LeakSanitizer or
# UndefinedBehaviorSanitizer (the asan preset), whatever its exit code: CTest ignores the exit code of a test that
# passes on its output, such as rom_missing, so such a test would otherwise pass with the report in it. These lines
# come last, after every add_test.
if(BUILD_TESTING)
    get_directory_property(FM_TESTS TESTS)
    set_tests_properties(${FM_TESTS} PROPERTIES
        FAIL_REGULAR_EXPRESSION "AddressSanitizer|LeakSanitizer|UndefinedBehaviorSanitizer|runtime error:")
endif()
