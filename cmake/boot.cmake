# The whole game, final-mutiny (src/dev/dev_boot.c): the game from its main loop, with the main program and
# all five overlays: the logos, the intro and the title (overlay 2), the menus (overlay 3), the match (overlay 4) and
# the Smackdown Mall with create-a-wrestler (overlay 5), beside overlay 1, the front end.
# CMakeLists.txt includes this file after cmake/match.cmake, when the match is built: the boot's game files are the
# match's and more, and the match's are compiled once for both programs.
#
# The program follows the decompilation's set "boot" (step 16 phase D), the whole game. The sets "devboot" (overlays
# 1, 2 and 4, up to the title) and "menus" (overlays 1 to 4) stay in the decompilation for its own checks, but this
# program is no longer built from them: their tables port/game_vars_devboot.tsv and port/game_vars_menus.tsv have no
# overlay 5, and nothing here stands in for a function of an overlay.
#
# The two programs keep apart what differs between them:
# - the variables: the decompilation's port/game_vars_boot.tsv has overlays 1, 2, 3 and 5 beside the main program and
#   overlay 4, whose memory they share on the N64 (tools/game_vars.py explains how the map says so). tools/game_vars.py
#   writes them into the build folder's boot_vars/, as cmake/match.cmake writes the match's into game_vars/;
# - the game files: the decompilation's tools/port_filelist.py --set boot lists them.

# The variables, written now while CMake configures, and again whenever the map or the tool changes.
set(fm_boot_vars_map ${FM_DECOMP_DIR}/port/game_vars_boot.tsv)
set(fm_boot_vars_dir ${CMAKE_BINARY_DIR}/boot_vars)
if(NOT EXISTS ${fm_boot_vars_map})
    message(STATUS "Boot: not built (${FM_DECOMP_DIR} has no port/game_vars_boot.tsv)")
    return()
endif()
file(MAKE_DIRECTORY ${fm_boot_vars_dir})
execute_process(
    COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/game_vars.py ${fm_boot_vars_map} ${fm_boot_vars_dir}
    RESULT_VARIABLE fm_boot_vars_result
    ERROR_VARIABLE fm_boot_vars_error)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fm_boot_vars_map})
if(NOT fm_boot_vars_result EQUAL 0)
    message(FATAL_ERROR "tools/game_vars.py could not write the boot's variables:\n${fm_boot_vars_error}")
endif()

# The game files of the boot, as cmake/match.cmake lists the match's.
fm_game_files(boot fm_boot_files fm_boot_list)
if(NOT fm_boot_files)
    message(STATUS "Boot: not built (no list of its game files)")
    return()
endif()
list(TRANSFORM fm_boot_files PREPEND ${FM_DECOMP_DIR}/)
# The files that the match does not have; the others are already compiled, in fm_match_game.
set(fm_boot_only ${fm_boot_files})
list(REMOVE_ITEM fm_boot_only ${fm_match_files})
list(LENGTH fm_boot_files fm_boot_count)
list(LENGTH fm_boot_only fm_boot_only_count)
message(STATUS "Boot: compiled from ${fm_boot_count} game files, ${fm_boot_only_count} of them beyond the match's")

add_library(fm_boot_game OBJECT ${fm_boot_only})
fm_game_code(fm_boot_game)
# As for the match's files (cmake/match.cmake says why).
fm_game_options(fm_boot_game ${FM_GAME_QUIET})

# The variables and the functions of the game's tables, port code.
add_library(fm_boot_vars OBJECT ${fm_boot_vars_dir}/game_vars.c ${fm_boot_vars_dir}/game_functions.c)
target_include_directories(fm_boot_vars PRIVATE src)
fm_strict(fm_boot_vars)

# The program: src/main.c with FM_BOOT, which runs the player's launch and --dev-boot. Its own objects come before every
# library, so the link takes the variables from fm_boot_vars and never looks for them elsewhere.
# src/resources.c and src/splash_faces.c make the splash screen's pictures with the game's loader before the game starts.
add_executable(final-mutiny src/main.c src/dev/dev_boot.c src/dev/dev_pads.c src/dev/frame_capture.c
    src/dev/hand_over.c src/dev/man_records.c src/dev/roster.c src/resources.c src/splash_faces.c
    $<TARGET_OBJECTS:fm_frame_scene> $<TARGET_OBJECTS:fm_draw_switches>
    $<TARGET_OBJECTS:fm_match_game> $<TARGET_OBJECTS:fm_boot_game>
    $<TARGET_OBJECTS:fm_boot_vars>)
fm_strict(final-mutiny)
target_compile_definitions(final-mutiny PRIVATE FM_VERSION="${PROJECT_VERSION}" FM_GAME_CODE FM_BOOT)
set_target_properties(final-mutiny PROPERTIES ENABLE_EXPORTS ON) # the names of its functions, for crash reports
file(STRINGS ${fm_boot_vars_dir}/game_vars_link.txt fm_boot_vars_link ENCODING UTF-8)
if(WIN32 AND NOT MINGW)
    list(TRANSFORM fm_boot_vars_link PREPEND "LINKER:/ALTERNATENAME:")
else()
    list(TRANSFORM fm_boot_vars_link PREPEND "LINKER:--defsym=")
endif()
target_link_options(final-mutiny PRIVATE ${fm_boot_vars_link})
target_link_libraries(final-mutiny PRIVATE fm_core $<$<PLATFORM_ID:Linux>:m>)
