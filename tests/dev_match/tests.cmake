# The developer match (src/dev/dev_match.c): whole matches of the game's own code, without its menus and without a
# window. CMakeLists.txt includes this file. All but the first two tests need the ROM, and end with 77 (skipped)
# without it. The logs that they write are made from the game's data, so they stay in the build folder.
set(expect ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/expect_exit.py)
# An option without its name must not take the next option for it.
add_test(NAME dev_match_no_name COMMAND final-mutiny --dev-match --headless --match-log --res-log)
set_tests_properties(dev_match_no_name PROPERTIES PASS_REGULAR_EXPRESSION "--match-log: a name must follow")
if(NOT TARGET fm_match)
    add_test(NAME dev_match_not_built COMMAND final-mutiny --dev-match --headless)
    set_tests_properties(dev_match_not_built PROPERTIES PASS_REGULAR_EXPRESSION "this build has no match")
    return()
endif()
add_test(NAME dev_match_window COMMAND final-mutiny --dev-match)
set_tests_properties(dev_match_window PROPERTIES PASS_REGULAR_EXPRESSION "there is no window for the match yet")

set(match $<TARGET_FILE:final-mutiny> --dev-match --headless)
set(twice ${CMAKE_CURRENT_LIST_DIR}/twice.txt)
set(log ${CMAKE_BINARY_DIR}/dev_match)

# The default match from its start to its natural end, and then a short one of every kind.
add_test(NAME dev_match COMMAND ${match})
add_test(NAME dev_match_kinds COMMAND ${match} --match-file ${CMAKE_CURRENT_LIST_DIR}/kinds.txt)
# A match that the pause menu starts again right after its decision: the one that begins then has none yet.
add_test(NAME dev_match_restart COMMAND ${expect} 0 "match 1 \\(restart\\): left after 42[0-9][0-9] frames"
                                        ${match} --match-file ${CMAKE_CURRENT_LIST_DIR}/restart.txt)
set_tests_properties(dev_match dev_match_kinds dev_match_restart PROPERTIES SKIP_RETURN_CODE 77)

# A file with the same short match twice, played in two runs: both runs must write the same log, and in each run the
# second match must go as the first. tools/match_log.py compares them.
set(compare ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/match_log.py)
# Without the ROM the two runs are skipped, so a test before them removes the logs of earlier runs: they must not be
# compared instead.
add_test(NAME dev_match_old_logs COMMAND ${CMAKE_COMMAND} -E rm -f ${log}_a.log ${log}_b.log ${log}_c.log)
set_tests_properties(dev_match_old_logs PROPERTIES FIXTURES_SETUP dev_match_no_logs)
add_test(NAME dev_match_log COMMAND ${match} --match-file ${twice} --match-log ${log}_a.log)
add_test(NAME dev_match_log_again COMMAND ${match} --match-file ${twice} --match-log ${log}_b.log)
add_test(NAME dev_match_log_other_seed COMMAND ${match} --match-file ${twice} --matches 1 --seed 25
                                               --match-log ${log}_c.log)
set_tests_properties(dev_match_log dev_match_log_again dev_match_log_other_seed PROPERTIES
    SKIP_RETURN_CODE 77 FIXTURES_SETUP dev_match_logs FIXTURES_REQUIRED dev_match_no_logs)
add_test(NAME dev_match_repeatable COMMAND ${compare} ${log}_a.log ${log}_b.log)
# Without the main program's variables and the drawing: some of those keep what the first match left there, as on the
# N64, such as which of the two frame buffers is next.
add_test(NAME dev_match_second_match COMMAND ${compare} ${log}_a.log ${log}_a.log --match 1 2
                                             --columns seed,phase,result,men,ring)
# The controls: a match from another seed must differ, and not in its seed alone. So must the second match's drawing.
add_test(NAME dev_match_detects_seed COMMAND ${expect} 1 "the logs differ at frame"
                                             ${compare} ${log}_a.log ${log}_c.log --match 1 1 --columns men)
add_test(NAME dev_match_detects_rest COMMAND ${expect} 1 "the logs differ at frame 1$"
                                             ${compare} ${log}_a.log ${log}_a.log --match 1 2)
set_tests_properties(dev_match_repeatable dev_match_second_match dev_match_detects_seed dev_match_detects_rest
    PROPERTIES SKIP_RETURN_CODE 77 FIXTURES_REQUIRED dev_match_logs)

# Each check of the program must see the mistake that is made for it, say so and end with exit code 1.
function(dev_match_detects name message)
    add_test(NAME dev_match_detects_${name} COMMAND ${expect} 1 "dev-match: FAIL: .*${message}" ${match} ${ARGN})
    set_tests_properties(dev_match_detects_${name} PROPERTIES SKIP_RETURN_CODE 77)
endfunction()
dev_match_detects(cap "the match is not over at its frame cap" --frame-cap 300)
dev_match_detects(order "load 4 is resource 0x1F4, where the N64 loads 0x1F3" --fault order --frame-cap 2)
dev_match_detects(no-loads "the match loaded too few resources" --fault no-loads --match-file ${twice} --matches 1)
dev_match_detects(block "the game's heap has" --fault block --match-file ${twice} --matches 1)
dev_match_detects(leak "more memory than at the first match's start" --fault leak --match-file ${twice} --matches 1)
dev_match_detects(no-frame "the game goes on without drawing a frame" --fault no-frame)
dev_match_detects(stop "the game ended before its last match was over" --fault stop)
dev_match_detects(wrong_file "line 4: there is no .wrestler." --match-file ${CMAKE_CURRENT_LIST_DIR}/wrong.txt)
dev_match_detects(few "only 2 matches are in it" --match-file ${twice} --matches 3)
# The same with a file that holds one match, the line given: here a match that the game could not play, or, for quit,
# one that random buttons may leave through the pause menu, which the planted mistake does not do.
function(dev_match_detects_in name message line)
    file(WRITE ${log}_${name}.txt "${name} ${line}\n")
    dev_match_detects(${name} "${message}" --match-file ${log}_${name}.txt ${ARGN})
endfunction()
dev_match_detects_in(quit "the match returned without a decision" "random-start=1" --fault quit)
dev_match_detects_in(men "flags 0x20CF need 4 men, and place 3 is empty" "flags=0x20CF")
dev_match_detects_in(controllers "with controller 4 in use, the places without one would get numbers above 4" "flags=0x8006 \
wrestlers=1,2,3,-1 costumes=0,0,0,-1 controllers=4,0,0,-1")
dev_match_detects_in(no_kind "flags 0x3 name no kind of match" "flags=3")
set(four "flags=0x400F wrestlers=1,2,3,4 costumes=0,0,0,0 controllers=0,0,0,0")
dev_match_detects_in(short_list "place 3 must be number 3 in the list" "${four} entrants=1:0:3;2:0:3")
dev_match_detects_in(other_list "place 4 must be number 4 in the list" "${four} entrants=1:0:3;2:0:3;3:0:3;5:0:3")
dev_match_detects_in(teams "the teams have 5 men, the list of entrants 4"
                     "${four} entrants=1:0:3;2:0:3;3:0:3;4:0:3 teams=1,1,1,2")
if(FM_SANITIZE)
    # LeakSanitizer sees the two leaks as well, at the end of the program. Here the program's own check is tested.
    set_tests_properties(dev_match_detects_leak dev_match_detects_block PROPERTIES
        ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
endif()
add_test(NAME dev_match_detects_hang COMMAND ${expect} 1 "the game hangs: no new frame for" ${match} --fault hang)
set_tests_properties(dev_match_detects_hang PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
set_tests_properties(dev_match_detects_no-frame PROPERTIES TIMEOUT 120)

# A file of matches can also be a pipe, which can be read only once.
add_test(NAME dev_match_pipe COMMAND ${expect} 0 "passed: 2 matches" sh -c "cat '${twice}' | \"$@\"" sh
                                     ${match} --match-file /dev/stdin)
# The options that write a file leave every file alone that is not an older log of their own.
add_test(NAME dev_match_keeps_files COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/keeps_files.py
                                            ${log}_files ${match})
set_tests_properties(dev_match_pipe dev_match_keeps_files PROPERTIES SKIP_RETURN_CODE 77)
