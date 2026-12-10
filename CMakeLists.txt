cmake_minimum_required(VERSION 3.24)

project(final-mutiny
    VERSION 0.0.1
    DESCRIPTION "Native PC port of No Mercy (Nintendo 64) built on LibUltraShip"
    LANGUAGES C)

option(FM_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# The decompilation, cloned beside this repository as "source" (github.com/soulsdweeb212/wwf-no-mercy). For now only
# its baserom.z64 is used, as one of the places where the program and the tests look for the ROM.
set(FM_DECOMP_DIR "${CMAKE_SOURCE_DIR}/../source" CACHE PATH "The No Mercy decompilation's folder")
get_filename_component(FM_DECOMP_DIR "${FM_DECOMP_DIR}" ABSOLUTE)
if(EXISTS "${FM_DECOMP_DIR}/baserom.z64")
    message(STATUS "ROM: found the decompilation's ${FM_DECOMP_DIR}/baserom.z64")
else()
    message(STATUS "ROM: none in ${FM_DECOMP_DIR}; give its path as an argument or in FM_ROM (the ROM test is skipped)")
endif()

# The port's own code is plain C17, compiled strictly. The game C from the decompilation (added in a later step) gets
# its own settings, because it was written for KMC GCC 2.7.2.
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(FM_WARNINGS -Wall -Wextra -Wpedantic -Werror=implicit-function-declaration)
    if(FM_SANITIZE)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

# Shared port code, linked into the program and the tests.
add_library(fm_core STATIC
    src/rom.c
    src/sha1.c)
target_include_directories(fm_core PUBLIC src)
target_compile_options(fm_core PRIVATE ${FM_WARNINGS})
target_compile_definitions(fm_core PRIVATE FM_DECOMP_ROM="${FM_DECOMP_DIR}/baserom.z64")

add_executable(final-mutiny src/main.c)
target_link_libraries(final-mutiny PRIVATE fm_core)
target_compile_options(final-mutiny PRIVATE ${FM_WARNINGS})
target_compile_definitions(final-mutiny PRIVATE FM_VERSION="${PROJECT_VERSION}")

include(CTest)
if(BUILD_TESTING)
    # sha1 and rom_order need no ROM. rom_check needs the player's ROM and is skipped without one (exit code 77).
    foreach(test sha1 rom_order)
        add_executable(test_${test} tests/test_${test}.c)
        target_link_libraries(test_${test} PRIVATE fm_core)
        target_compile_options(test_${test} PRIVATE ${FM_WARNINGS})
        add_test(NAME ${test} COMMAND test_${test})
    endforeach()
    add_executable(test_rom tests/test_rom.c)
    target_link_libraries(test_rom PRIVATE fm_core)
    target_compile_options(test_rom PRIVATE ${FM_WARNINGS})
    add_test(NAME rom_check COMMAND test_rom)
    set_tests_properties(rom_check PROPERTIES SKIP_RETURN_CODE 77)
endif()
