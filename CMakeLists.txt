# 3.25: add_subdirectory and FetchContent take SYSTEM (cmake/libultraship.cmake).
cmake_minimum_required(VERSION 3.25)

project(final-mutiny
    VERSION 0.0.1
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

# The settings for the game's C. It was written for KMC GCC 2.7.2 on the N64; these settings make GCC and Clang read it
# the same way for a 64-bit PC, and stop the build on code that would cut a 64-bit pointer down to 32 bits. The build
# type's own options still apply, so a Debug build keeps its debug information (-g) and no optimisation, and the game's
# C can be stepped through in a debugger. Every game file gets its settings from this one function. The decompilation's
# tools/port_check.py compiles single files with the same settings; keep the two the same.
# Adapted from Turnbuckle Dive's td_game_code() (MIT, Copyright (c) 2026 soulsdweeb212).
function(fm_game_code target)
    # C17 with GNU extensions (-std=gnu17): the game's C uses GCC extensions, and old-style "()" declarations, which the
    # newer C23 rejects.
    set_target_properties(${target} PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS ON)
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
    target_compile_options(${target} PRIVATE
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
        # Every local variable starts as zero. A game function that reads a local before it sets it reads whatever the
        # N64's stack held; with zeros the PC gives the same result on every run.
        -ftrivial-auto-var-init=zero
        # A call to a function that has no declaration: the compiler would take its result as a 32-bit int, which cuts
        # a returned 64-bit pointer in half.
        -Werror=implicit-function-declaration
        # A pointer stored in an integer, or an integer in a pointer, without a cast.
        -Werror=int-conversion
        # A pointer cast to a smaller integer, or such an integer cast to a pointer: on the N64 both are 32 bits, on a
        # 64-bit PC the pointer would lose its upper half.
        -Werror=pointer-to-int-cast -Werror=int-to-pointer-cast
        # In a Debug build, the debug information also holds the game's macros, so a debugger knows their names.
        $<$<CONFIG:Debug>:-g3>)
endfunction()

# The warnings that files of our own compiled with the game's settings (the viewer's viewer_game.c) are held to, as the
# port's other code is: -Wall -Wextra (-Wpedantic is left out: the game's headers use GCC extensions on purpose).
set(FM_GAME_WARNINGS -Wall -Wextra)

# Game code is built when the decompilation is there, with the game's PC code, and the compiler is GCC or Clang, whose
# options and extensions the game's C needs. Otherwise the build leaves it out and final-mutiny only checks the ROM: on
# CI, which has no copy of the decompilation, and with MSVC's options (Visual Studio's compiler, and clang-cl, which
# CMake also reports as MSVC). Configure prints which case it is.
set(FM_GAME_CODE OFF)
if(MSVC)
    message(STATUS "Game code: not built (the game's C needs GCC or Clang, and this compiler takes MSVC's options)")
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
else()
    set(FM_GAME_CODE ON)
    message(STATUS "Game code: compiled from ${FM_DECOMP_DIR}")
endif()

# Our port code, linked into the program and the tests. Besides the ROM check, it holds what the game's C calls in the
# port: port.h's functions (src/port.c, port_rom_read in src/rom.c, and the heap in src/game_heap.c) and the game
# variables that the port defines until the game's data is compiled (src/game_data.c). All of it is built even without
# game code, so CI compiles it with both of its compilers; the heap and the variables are only linked into a program
# that uses game code.
add_library(fm_core STATIC
    src/rom.c
    src/sha1.c
    src/port.c
    src/game_heap.c
    src/game_data.c)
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
    target_link_libraries(fm_game INTERFACE fm_core)

    # Compiled with the game's settings but never linked: it stops the build if src/game.h and the decompilation's
    # port.h and port_decls.h ever declare what they share differently (src/game_check.c explains how). fm_game
    # depends on it, so the check also runs when only one program is built.
    add_library(fm_game_check OBJECT src/game_check.c)
    fm_game_code(fm_game_check)
    target_include_directories(fm_game_check PRIVATE src)
    add_dependencies(fm_game fm_game_check)

    # Our code that calls the game's loader, used by the program and the rom_loader test. WHOLE_ARCHIVE: every game
    # file in fm_game goes into each program that uses game code, even a file that nothing calls yet, so the link names
    # every function or variable that a game file needs and the build does not have yet. From a plain static library
    # the linker would take only the files that are called, and leave out what the others are missing.
    add_library(fm_resources STATIC src/resources.c)
    target_link_libraries(fm_resources PUBLIC "$<LINK_LIBRARY:WHOLE_ARCHIVE,fm_game>")
    fm_strict(fm_resources)
endif()

add_executable(final-mutiny src/main.c)
target_link_libraries(final-mutiny PRIVATE fm_core)
fm_strict(final-mutiny)
target_compile_definitions(final-mutiny PRIVATE FM_VERSION="${PROJECT_VERSION}")
if(FM_GAME_CODE)
    # With game code, the program runs the game's ROM loader after the ROM check (src/main.c).
    target_link_libraries(final-mutiny PRIVATE fm_resources)
    target_compile_definitions(final-mutiny PRIVATE FM_GAME_CODE)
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

    # The program itself, started with a ROM that does not exist: it must start and say so. CI runs it, with no ROM.
    add_test(NAME rom_missing COMMAND final-mutiny ${CMAKE_BINARY_DIR}/no-rom-here.z64)
    set_tests_properties(rom_missing PROPERTIES PASS_REGULAR_EXPRESSION "no-rom-here\\.z64: file not found")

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
        set_tests_properties(rom_loader_detects_change PROPERTIES
            SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "FAIL: the digest of the 19458 resources of .* is [0-9a-f]+, expected")
    endif()
endif()

if(FM_BUILD_HELLO)
    # Visual Studio's 32-bit compiler would only fail after vcpkg has spent minutes building 64-bit libraries, so stop
    # at once if it is the one in use.
    if(MSVC AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "This is Visual Studio's 32-bit compiler. Delete the build folder, open the "
                            "\"x64 Native Tools Command Prompt for VS 2022\" and configure again.")
    endif()
    include(cmake/libultraship.cmake)

    # What the programs that open a LibUltraShip window share: its start-up (src/context.cpp), whether OpenGL can draw
    # here (src/opengl_check.cpp), the game picture's size, matrices and read-back (src/frame.cpp), and the Debug menu
    # of LibUltraShip's own windows (src/debug.cpp). PUBLIC: what
    # links fm_window also gets LibUltraShip and these settings. LibUltraShip keeps its GBI choice private; code that
    # builds display lists must use the same one. Its headers include <windows.h> on Windows, whose min and max macros
    # would break std::min and std::max. f3d_o2r: the programs open f3d.o2r, LibUltraShip's shaders, when they start.
    add_library(fm_window STATIC src/context.cpp src/frame.cpp src/opengl_check.cpp src/debug.cpp)
    target_link_libraries(fm_window PUBLIC libultraship)
    target_include_directories(fm_window PUBLIC src)
    target_compile_definitions(fm_window PUBLIC F3DEX_GBI_2 $<$<PLATFORM_ID:Windows>:NOMINMAX>)
    fm_strict(fm_window)
    add_dependencies(fm_window f3d_o2r)

    add_executable(hello hello/main.cpp)
    target_link_libraries(hello PRIVATE fm_window)
    fm_strict(hello)

    if(BUILD_TESTING)
        # How the program finds out whether OpenGL can draw the game (src/opengl_check.h), where it cannot: no screen
        # needed (tests/opengl_check/main.cpp says what it checks).
        add_executable(test_opengl_check tests/opengl_check/main.cpp)
        target_link_libraries(test_opengl_check PRIVATE fm_window)
        fm_strict(test_opengl_check)
        add_test(NAME opengl_check COMMAND test_opengl_check)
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
                if(FM_SANITIZE)
                    # In the asan preset the window's GPU driver and SDL's sound thread keep a few blocks to the end
                    # that the program cannot free (hello shows the same ones), and LeakSanitizer would report them
                    # and fail the test. So these tests run without LeakSanitizer; AddressSanitizer's memory errors
                    # and UndefinedBehaviorSanitizer still stop the viewer and fail it.
                    set_tests_properties(viewer_check viewer_check_detects_change PROPERTIES
                        ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
                endif()
            else()
                message(STATUS "viewer_check: not added (no Python 3, which computes its reference, was found)")
            endif()
        endif()
    endif()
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
