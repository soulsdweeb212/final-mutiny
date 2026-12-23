# The developer boot, final-mutiny-boot (src/dev/dev_boot.c): the game from its main loop, with the main program and
# overlays 1 to 4: the logos, the intro and the title (overlay 2), the menus (overlay 3) and the match (overlay 4).
# CMakeLists.txt includes this file after cmake/match.cmake, when the match is built: the boot's game files are the
# match's and more, and the match's are compiled once for both programs.
#
# The program follows the decompilation's set "menus" (step 16 phase C). The set "devboot" (overlays 1, 2 and 4, up
# to the title) stays in the decompilation for its own checks, but this program is no longer built from it: its table
# port/game_vars_devboot.tsv has no overlay 3, and overlay 3's functions are real here, not stand-ins.
#
# The two programs keep apart what differs between them:
# - the variables: the decompilation's port/game_vars_menus.tsv has overlays 1, 2 and 3 beside the main program and
#   overlay 4, whose memory they share on the N64 (tools/game_vars.py explains how the map says so). tools/game_vars.py
#   writes them into the build folder's boot_vars/, as cmake/match.cmake writes the match's into game_vars/;
# - the game files: the decompilation's tools/port_filelist.py --set menus lists them;
# - the stand-ins for overlay 5 (create-a-wrestler), which overlay 1 calls (src/stand_ins_boot.c).

# The variables, written now while CMake configures, and again whenever the map or the tool changes.
set(fm_boot_vars_map ${FM_DECOMP_DIR}/port/game_vars_menus.tsv)
set(fm_boot_vars_dir ${CMAKE_BINARY_DIR}/boot_vars)
if(NOT EXISTS ${fm_boot_vars_map})
    message(STATUS "Boot: not built (${FM_DECOMP_DIR} has no port/game_vars_menus.tsv)")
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
set(fm_boot_list ${fm_boot_vars_dir}/boot_files.txt)
set(fm_boot_depends ${fm_boot_vars_dir}/boot_depends.txt)
execute_process(
    COMMAND ${Python3_EXECUTABLE} -B ${FM_DECOMP_DIR}/tools/port_filelist.py --decomp ${FM_DECOMP_DIR} --set menus
            --output ${fm_boot_list} --depends ${fm_boot_depends}
    WORKING_DIRECTORY ${FM_DECOMP_DIR}
    RESULT_VARIABLE fm_boot_result
    OUTPUT_QUIET
    ERROR_VARIABLE fm_boot_error)
if(NOT fm_boot_result EQUAL 0)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${FM_DECOMP_DIR}/build.json ${FM_DECOMP_DIR}/tools/port_filelist.py)
    message(WARNING "Boot: not built. The decompilation's tools/port_filelist.py could not list its files:\n"
                    "${fm_boot_error}")
    return()
endif()
file(STRINGS ${fm_boot_list} fm_boot_files ENCODING UTF-8)
file(STRINGS ${fm_boot_depends} fm_boot_watch ENCODING UTF-8)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${fm_boot_watch})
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
target_compile_options(fm_boot_game PRIVATE
    -Wno-incompatible-pointer-types -Wno-pointer-sign
    $<$<C_COMPILER_ID:Clang>:-Wno-deprecated-non-prototype>)

# The stand-ins, with the game's settings: they have the types of overlay 1's declarations (src/stand_ins_boot.c).
add_library(fm_boot_stand_ins OBJECT src/stand_ins_boot.c)
fm_game_code(fm_boot_stand_ins)
target_include_directories(fm_boot_stand_ins PRIVATE src)
target_compile_options(fm_boot_stand_ins PRIVATE ${FM_GAME_WARNINGS})

# The variables and the functions of the game's tables, port code.
add_library(fm_boot_vars OBJECT ${fm_boot_vars_dir}/game_vars.c ${fm_boot_vars_dir}/game_functions.c)
target_include_directories(fm_boot_vars PRIVATE src)
fm_strict(fm_boot_vars)

# The program: src/main.c with FM_BOOT, which runs --dev-boot. Its own objects come before every library, so the link
# takes the variables from fm_boot_vars and never looks for them elsewhere.
add_executable(final-mutiny-boot src/main.c src/dev/dev_boot.c src/dev/dev_pads.c src/dev/frame_capture.c
    $<TARGET_OBJECTS:fm_match_game> $<TARGET_OBJECTS:fm_boot_game> $<TARGET_OBJECTS:fm_boot_stand_ins>
    $<TARGET_OBJECTS:fm_boot_vars>)
fm_strict(final-mutiny-boot)
target_compile_definitions(final-mutiny-boot PRIVATE FM_VERSION="${PROJECT_VERSION}" FM_GAME_CODE FM_BOOT)
set_target_properties(final-mutiny-boot PROPERTIES ENABLE_EXPORTS ON) # the names of its functions, for crash reports
file(STRINGS ${fm_boot_vars_dir}/game_vars_link.txt fm_boot_vars_link ENCODING UTF-8)
if(WIN32 AND NOT MINGW)
    list(TRANSFORM fm_boot_vars_link PREPEND "LINKER:/ALTERNATENAME:")
else()
    list(TRANSFORM fm_boot_vars_link PREPEND "LINKER:--defsym=")
endif()
target_link_options(final-mutiny-boot PRIVATE ${fm_boot_vars_link})
target_link_libraries(final-mutiny-boot PRIVATE fm_core $<$<PLATFORM_ID:Linux>:m>)
