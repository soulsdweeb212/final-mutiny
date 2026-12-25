# The tests of the debugging tools (docs/GAME_CODE.md, "Finding a fault in a match"). CMakeLists.txt includes this file.

# The resource log (src/res_log.c): no ROM and no game code. Each control plants a fault, which the test must report.
add_executable(res_log_test tests/debug_kit/res_log.c)
target_link_libraries(res_log_test PRIVATE fm_core)
fm_strict(res_log_test)
add_test(NAME res_log COMMAND res_log_test ${CMAKE_BINARY_DIR}/res_log_test.txt)
foreach(control
        "no-frame|the watch function sees each load, in order, with its frame"
        "late|the file holds one line for each load"
        "swap|the watch function sees each load, in order, with its frame")
    string(REPLACE "|" ";" control "${control}")
    list(GET control 0 name)
    list(GET control 1 message)
    add_test(NAME res_log_${name} COMMAND res_log_test ${CMAKE_BINARY_DIR}/res_log_test_${name}.txt ${name})
    set_tests_properties(res_log_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL: ${message}")
endforeach()

# The program compiles everywhere. The tests that let it crash run on Linux, where the report has the functions.
add_executable(crash_report_test tests/debug_kit/crash.c)
target_link_libraries(crash_report_test PRIVATE fm_core)
fm_strict(crash_report_test)
set(check ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/debug_kit/check.py)
if(Python3_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(crash ${check} crash $<TARGET_FILE:crash_report_test> ${PROJECT_SOURCE_DIR}/tests/debug_kit/crash.c)
    set(modes clean read wild call divide stack fatal hang)
    set(sanitized "")
    if(FM_SANITIZE)
        # Mistakes that only the sanitizers notice: a read past an array's end, and a shift by too many bits.
        list(APPEND modes overread shift)
        set(sanitized --sanitized)
    endif()
    foreach(mode ${modes})
        add_test(NAME crash_report_${mode} COMMAND ${crash} ${mode} ${sanitized})
    endforeach()
    # Without crash_report_install, the check must miss the report.
    foreach(mode read fatal)
        add_test(NAME crash_report_${mode}_no-report COMMAND ${crash} ${mode} ${sanitized} --no-report)
        set_tests_properties(crash_report_${mode}_no-report PROPERTIES
            PASS_REGULAR_EXPRESSION "FAIL: (the report says )?where the game was")
    endforeach()
endif()

if(TARGET fm_match)
    # The game's own code with its files of the match (tests/debug_kit/match.c): no ROM needed.
    add_executable(debug_match_test tests/debug_kit/match.c)
    target_link_libraries(debug_match_test PRIVATE fm_match)
    fm_strict(debug_match_test)
    if(FM_SANITIZE)
        # A planted read past the last man's record, inside a game function: AddressSanitizer must name the game's file
        # and line. The same call for the last man reports nothing.
        set(read ${check} read $<TARGET_FILE:debug_match_test> ${FM_DECOMP_DIR}/src/ovl4/func_801161E8.c)
        add_test(NAME planted_read COMMAND ${read} 4)
        add_test(NAME planted_read_clean COMMAND ${read} 3)
    endif()
    # gdb, where it is installed, on a Debug build, whose debug information has the game's macros (-g3). Not with
    # clang-cl, whose debug information is Visual Studio's, which gdb does not read.
    find_program(FM_GDB gdb)
    if(FM_GDB AND CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT MSVC)
        set(gdb_check ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/debug_kit/gdb_check.py
                      ${FM_GDB} $<TARGET_FILE:debug_match_test> ${PROJECT_SOURCE_DIR}/tools/gdb/man.py
                      ${FM_DECOMP_DIR}/include/port.h ${CMAKE_C_COMPILER_ID})
        add_test(NAME gdb_man COMMAND ${gdb_check})
        add_test(NAME gdb_man_health COMMAND ${gdb_check} health)
        add_test(NAME gdb_man_no-macro COMMAND ${gdb_check} no-macro)
        set_tests_properties(gdb_man PROPERTIES SKIP_RETURN_CODE 77)
        set_tests_properties(gdb_man_health PROPERTIES SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "FAIL: .gdb. man\nprinted\n.*health 150/255")
        set_tests_properties(gdb_man_no-macro PROPERTIES SKIP_RETURN_CODE 77
            PASS_REGULAR_EXPRESSION "FAIL: .gdb. print RES_COUNTER\nprinted")
    endif()
endif()
