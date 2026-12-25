# The game files of one of the decompilation's sets ("match" or "boot"), for cmake/match.cmake and cmake/boot.cmake.
#
#     fm_game_files(SET FILES_VAR LIST_VAR)
#
# sets FILES_VAR to the set's game files, as paths relative to the decompilation (src/main/bcopy.c), and LIST_VAR to
# the file that lists them, one per line. Both are left empty when there is no list; configure then says why.
#
# The decompilation's tools/port_filelist.py works out the list (its docs/port.md says how) from data that the
# decompilation's build extracts from the ROM. A clone without the ROM (CI, a release) has no such data, so the
# decompilation also keeps the list it last worked out, port/game_files_SET.txt ("The kept lists, for a machine with no
# ROM" in its docs/port.md). Where the tool can run, this uses the tool's list and warns when the kept one differs,
# since a build without the ROM would then compile another set of files; the test game_files_kept_SET fails then. Where
# the tool cannot run, it uses the kept list. The tool also writes the paths of every file it read, and CMake configures
# again when one of those changes, so the list follows the decompilation.
#
# Adapted in part from Turnbuckle Dive's CMakeLists.txt (MIT, Copyright (c) 2026 soulsdweeb212).

set(FM_GAME_FILES_DIR ${CMAKE_BINARY_DIR}/game_files)

function(fm_game_files set files_var list_var)
    set(kept_list ${FM_DECOMP_DIR}/port/game_files_${set}.txt)
    set(tool_list ${FM_GAME_FILES_DIR}/${set}_files.txt)
    set(tool_depends ${FM_GAME_FILES_DIR}/${set}_depends.txt)
    file(MAKE_DIRECTORY ${FM_GAME_FILES_DIR})
    execute_process(
        COMMAND ${Python3_EXECUTABLE} -B ${FM_DECOMP_DIR}/tools/port_filelist.py --decomp ${FM_DECOMP_DIR} --set ${set}
                --output ${tool_list} --depends ${tool_depends}
        WORKING_DIRECTORY ${FM_DECOMP_DIR}
        RESULT_VARIABLE tool_result
        OUTPUT_QUIET
        ERROR_VARIABLE tool_error)
    string(STRIP "${tool_error}" tool_error)

    set(kept_files "")
    if(EXISTS ${kept_list})
        file(STRINGS ${kept_list} kept_files ENCODING UTF-8)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${kept_list})
    endif()

    if(tool_result EQUAL 0)
        file(STRINGS ${tool_list} tool_files ENCODING UTF-8)
        file(STRINGS ${tool_depends} tool_watch ENCODING UTF-8)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${tool_watch})
        if(NOT kept_files STREQUAL tool_files)
            message(WARNING "Game code: ${kept_list} is missing or out of date, so a build without the ROM (CI, a "
                            "release) would compile another set of files. This build compiles the list the tool works "
                            "out now. To write the file again, run in the decompilation's folder, and commit it:\n"
                            "  python3 tools/port_filelist.py --set ${set} > port/game_files_${set}.txt")
        endif()
        # The test game_files_kept (CMakeLists.txt) compares the two files.
        set_property(GLOBAL APPEND PROPERTY FM_GAME_FILES_CHECKED "${set}|${kept_list}|${tool_list}")
        set(${files_var} ${tool_files} PARENT_SCOPE)
        set(${list_var} ${tool_list} PARENT_SCOPE)
        return()
    endif()

    # The next build configures again once the cause is fixed (the decompilation's build run, or a game file mended):
    # CMake watches the tool, build.json, the decompilation's folders, whose dates change when build.py creates its
    # build/ and asm/ folders, and the files the last complete list depended on.
    set(watch ${FM_DECOMP_DIR} ${FM_DECOMP_DIR}/build.json ${FM_DECOMP_DIR}/tools/port_filelist.py)
    foreach(dir build asm asm/data)
        if(IS_DIRECTORY ${FM_DECOMP_DIR}/${dir})
            list(APPEND watch ${FM_DECOMP_DIR}/${dir})
        endif()
    endforeach()
    if(EXISTS ${tool_depends})
        file(STRINGS ${tool_depends} last_depends ENCODING UTF-8)
        foreach(path IN LISTS last_depends)
            if(EXISTS ${path})
                list(APPEND watch ${path})
            endif()
        endforeach()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${watch})

    if(NOT kept_files)
        message(WARNING "Game code: no list of the set ${set}'s files: the decompilation has no "
                        "port/game_files_${set}.txt, and its tools/port_filelist.py could not list them (run the "
                        "decompilation's build.py once if its build folder is missing):\n${tool_error}")
        set(${files_var} "" PARENT_SCOPE)
        set(${list_var} "" PARENT_SCOPE)
        return()
    endif()
    if(IS_DIRECTORY ${FM_DECOMP_DIR}/asm/data)
        message(WARNING "Game code: tools/port_filelist.py could not list the set ${set}'s files, so this build "
                        "compiles port/game_files_${set}.txt, which it could not check:\n${tool_error}")
    else()
        # The usual case without the ROM: the decompilation's build has never run, so the tool has no data.
        message(STATUS "Game code: the set ${set}'s files are port/game_files_${set}.txt, not checked (the "
                       "decompilation's build has not extracted the ROM's data, which tools/port_filelist.py needs)")
    endif()
    set(${files_var} ${kept_files} PARENT_SCOPE)
    set(${list_var} ${kept_list} PARENT_SCOPE)
endfunction()
