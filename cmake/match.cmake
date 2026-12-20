# The game's variables, which every program with game code links, and every game file that a match needs.
# CMakeLists.txt includes this file when there is game code (FM_GAME_CODE). A program that runs the match links these
# together:
#
#     target_link_libraries(PROGRAM PRIVATE fm_match)
#
# Adapted in part from Turnbuckle Dive's CMakeLists.txt (MIT, Copyright (c) 2026 soulsdweeb212).

# The variables (src/game_vars.h). tools/game_vars.py turns the map into C in the build folder: game_vars.c defines
# every variable the game files use, game_functions.c lists the functions that the game's tables of addresses hold, and
# game_vars_link.txt lists the functions that some game files call under a second name. CMake runs it now, while it
# configures, and again whenever the map or the tool changes.
set(fm_vars_map ${FM_DECOMP_DIR}/port/game_vars.tsv)
set(fm_vars_dir ${CMAKE_BINARY_DIR}/game_vars)
file(MAKE_DIRECTORY ${fm_vars_dir})
execute_process(
    COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/game_vars.py ${fm_vars_map} ${fm_vars_dir}
    RESULT_VARIABLE fm_vars_result
    ERROR_VARIABLE fm_vars_error)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${fm_vars_map} ${PROJECT_SOURCE_DIR}/tools/game_vars.py)
if(NOT fm_vars_result EQUAL 0)
    message(FATAL_ERROR "tools/game_vars.py could not write the game's variables:\n${fm_vars_error}")
endif()
add_library(fm_game_vars STATIC ${fm_vars_dir}/game_vars.c)
fm_strict(fm_game_vars)
# fm_core's functions that fill the variables (src/game_vars_fill.c, src/overlay.c) read the map in it, so whatever
# links these variables links fm_core after them. fm_core itself links no variables: the match's programs take these,
# the developer boot its own (cmake/boot.cmake), and the tests that fill a small map of their own define it themselves.
target_link_libraries(fm_game_vars PUBLIC fm_core)

# The game files of a match, compiled in place from the decompilation: those that a match reaches from its start, and
# all of overlay 4. The decompilation's tools/port_filelist.py works out the list (its docs/port.md says how). It also
# writes the paths of every file it read, and CMake configures again when one of those changes, so the list always
# follows the decompilation. The tool reads data that the decompilation's own build extracts from the ROM, so that build
# must have run once.
set(fm_match_list ${fm_vars_dir}/match_files.txt)
set(fm_match_depends ${fm_vars_dir}/match_depends.txt)
execute_process(
    COMMAND ${Python3_EXECUTABLE} -B ${FM_DECOMP_DIR}/tools/port_filelist.py --decomp ${FM_DECOMP_DIR} --set match
            --output ${fm_match_list} --depends ${fm_match_depends}
    WORKING_DIRECTORY ${FM_DECOMP_DIR}
    RESULT_VARIABLE fm_match_result
    OUTPUT_QUIET
    ERROR_VARIABLE fm_match_error)
if(NOT fm_match_result EQUAL 0)
    # The next build configures again, so a run of the decompilation's build is enough to mend it.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${FM_DECOMP_DIR}/build.json ${FM_DECOMP_DIR}/tools/port_filelist.py)
    message(WARNING "Match: not built. The decompilation's tools/port_filelist.py could not list its files (run the "
                    "decompilation's build.py once if its build folder is missing):\n${fm_match_error}")
    return()
endif()
file(STRINGS ${fm_match_list} fm_match_files ENCODING UTF-8)
file(STRINGS ${fm_match_depends} fm_match_watch ENCODING UTF-8)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fm_match_watch})
list(LENGTH fm_match_files fm_match_count)
list(TRANSFORM fm_match_files PREPEND ${FM_DECOMP_DIR}/)
message(STATUS "Match: compiled from ${fm_match_count} game files")

add_library(fm_match_game OBJECT ${fm_match_files})
fm_game_code(fm_match_game)
# Three warnings are off here. Game files keep the N64's own declarations: many pass a record to a function that knows
# it under another type's name, some declare a function without its parameters, and one reads bytes declared as char
# through a pointer to u8. Whether the two sides of such a call agree on the PC is checked by the decompilation's
# tools/port_calls.py and tools/port_layouts.py, which look at what the compiler only guesses from the names.
target_compile_options(fm_match_game PRIVATE
    -Wno-incompatible-pointer-types -Wno-pointer-sign
    $<$<C_COMPILER_ID:Clang>:-Wno-deprecated-non-prototype>)
# The functions in the game's tables, and the stand-in for overlay 1's entry, which func_800007AC names for the time
# overlay 1 is loaded and which this program never calls (src/stand_ins_match.c).
add_library(fm_match_functions OBJECT ${fm_vars_dir}/game_functions.c src/stand_ins_match.c)
target_include_directories(fm_match_functions PRIVATE src)
fm_strict(fm_match_functions)

# fm_match: everything above, as one name to link. The game files go in as object files, whole, so the link stops and
# names every function or variable that one of them needs and the build does not have. Such a program must not link
# fm_game or fm_resources as well: those hold some of the same files.
add_library(fm_match INTERFACE)
# The linker gives these functions their second name. Windows' linkers have an option of their own for that.
file(STRINGS ${fm_vars_dir}/game_vars_link.txt fm_vars_link ENCODING UTF-8)
if(WIN32 AND NOT MINGW)
    list(TRANSFORM fm_vars_link PREPEND "LINKER:/ALTERNATENAME:")
else()
    list(TRANSFORM fm_vars_link PREPEND "LINKER:--defsym=")
endif()
target_sources(fm_match INTERFACE $<TARGET_OBJECTS:fm_match_game> $<TARGET_OBJECTS:fm_match_functions>)
target_link_options(fm_match INTERFACE ${fm_vars_link})
target_link_libraries(fm_match INTERFACE fm_game_vars fm_core $<$<PLATFORM_ID:Linux>:m>)

# The target match_compile_check: gcc and clang both read every game file of the match with the settings that this build
# gives them, and any error or warning fails it. Not a part of a normal build, which uses one compiler.
add_custom_target(match_compile_check
    COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/compile_check.py
            ${CMAKE_BINARY_DIR}/compile_commands.json ${fm_match_list} ${FM_DECOMP_DIR}
    COMMENT "Reading the match's game files with gcc and clang"
    USES_TERMINAL VERBATIM)
