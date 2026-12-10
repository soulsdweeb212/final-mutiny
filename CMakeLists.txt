# 3.25: add_subdirectory and FetchContent take SYSTEM (cmake/libultraship.cmake).
cmake_minimum_required(VERSION 3.25)

project(final-mutiny
    VERSION 0.0.1
    DESCRIPTION "Native PC port of No Mercy (Nintendo 64) built on LibUltraShip"
    LANGUAGES C CXX)

option(FM_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(FM_BUILD_HELLO "Build hello, the LibUltraShip window test (needs the lib/libultraship submodule)" ON)

# The decompilation, cloned beside this repository as "source" (github.com/soulsdweeb212/wwf-no-mercy). For now only
# its baserom.z64 is used, as one of the places where the program and the tests look for the ROM.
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

# Shared port code, linked into the program and the tests.
add_library(fm_core STATIC
    src/rom.c
    src/sha1.c)
target_include_directories(fm_core PUBLIC src)
fm_strict(fm_core)
target_compile_definitions(fm_core PRIVATE FM_DECOMP_ROM="${FM_DECOMP_DIR}/baserom.z64")

add_executable(final-mutiny src/main.c)
target_link_libraries(final-mutiny PRIVATE fm_core)
fm_strict(final-mutiny)
target_compile_definitions(final-mutiny PRIVATE FM_VERSION="${PROJECT_VERSION}")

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
    # here (src/opengl_check.cpp), and the game picture's size, matrices and read-back (src/frame.cpp). PUBLIC: what
    # links fm_window also gets LibUltraShip and these settings. LibUltraShip keeps its GBI choice private; code that
    # builds display lists must use the same one. Its headers include <windows.h> on Windows, whose min and max macros
    # would break std::min and std::max. f3d_o2r: the programs open f3d.o2r, LibUltraShip's shaders, when they start.
    add_library(fm_window STATIC src/context.cpp src/frame.cpp src/opengl_check.cpp)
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
