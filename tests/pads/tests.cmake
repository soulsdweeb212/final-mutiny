# The players and the pads of the developer match (src/dev/dev_pads.h): pad files recorded and replayed, pad scripts,
# the pad bot and --players. tests/dev_match/tests.cmake includes this file, in a build with the match; ${match},
# ${expect} and ${compare} are its. The pad files here are made by the tests: plain inputs from tests/pads/make_pads.py
# or the pad bot's, recorded in the build folder.
set(pads ${CMAKE_CURRENT_LIST_DIR})
set(make_pads ${Python3_EXECUTABLE} -B ${pads}/make_pads.py)
set(p ${CMAKE_BINARY_DIR}/pads)

# Without the ROM the runs are skipped, so the files of earlier runs go first: they must not be compared instead.
add_test(NAME pads_old_files COMMAND ${CMAKE_COMMAND} -E rm -f ${p}_bot.pads ${p}_bot_a.log ${p}_bot_b.log
                                     ${p}_plain.log ${p}_plain_again.log ${p}_changed.log ${p}_two.log
                                     ${p}_kinds.pads ${p}_kinds_a.log ${p}_kinds_b.log ${p}_one.log ${p}_none.log)
set_tests_properties(pads_old_files PROPERTIES FIXTURES_SETUP pads_no_files)
# Two pad files of plain inputs, the second with one byte changed: the buttons of controller 1 in read 1001, which the
# match's frame 1001 is made with (frame 1000 in the file's terms: src/dev/dev_pads.h).
add_test(NAME pads_make COMMAND ${make_pads} ${p}_plain.pads 3000 5)
add_test(NAME pads_make_changed COMMAND ${make_pads} ${p}_changed.pads 3000 5 --change 24016)
set_tests_properties(pads_make pads_make_changed PROPERTIES FIXTURES_SETUP pads_made FIXTURES_REQUIRED pads_no_files)

# One player, played by the pad bot from seed 7 to a decision with result bit 0x2000 or 0x4000, the two kinds for which
# the game keeps the loser's last move (func_80118A20; a pinfall and a submission, as far as is known), with every read
# recorded; then the recording replayed. Both runs must write the same log, frame by frame.
set(decision "decided at frame [0-9]+ with result 0x[0-9A-F]{4}[2-7A-F][0-9A-F]{3}")
add_test(NAME pads_bot COMMAND ${expect} 0 "${decision}" ${match} --players 1 --pad-bot 7 --record-pads ${p}_bot.pads
                               --match-log ${p}_bot_a.log)
add_test(NAME pads_replay COMMAND ${expect} 0 "${decision}" ${match} --players 1 --replay-pads ${p}_bot.pads
                                  --match-log ${p}_bot_b.log)
set_tests_properties(pads_bot PROPERTIES FIXTURES_SETUP pads_recorded FIXTURES_REQUIRED pads_no_files)
set_tests_properties(pads_replay PROPERTIES FIXTURES_SETUP pads_replayed FIXTURES_REQUIRED pads_recorded)
add_test(NAME pads_replay_same COMMAND ${compare} ${p}_bot_a.log ${p}_bot_b.log)
set_tests_properties(pads_replay_same PROPERTIES FIXTURES_REQUIRED "pads_recorded;pads_replayed")
# The control: the same recording with other options, where the players differ, is out of step and fails.
add_test(NAME pads_detects_other_options COMMAND ${expect} 1 "FAIL: .*the pad file is out of step" ${match}
                                                 --players 0 --replay-pads ${p}_bot.pads)
set_tests_properties(pads_detects_other_options PROPERTIES FIXTURES_REQUIRED pads_recorded)

# The plain pad file twice and the changed one, each for the first 2000 frames. The first two logs must be the same;
# the changed one must differ first at frame 1001.
foreach(run plain plain_again changed)
    set(file ${p}_plain.pads)
    if(run STREQUAL "changed")
        set(file ${p}_changed.pads)
    endif()
    add_test(NAME pads_replay_${run} COMMAND ${match} --players 1 --replay-pads ${file} --stop-after 2000
                                             --match-log ${p}_${run}.log)
    set_tests_properties(pads_replay_${run} PROPERTIES FIXTURES_SETUP pads_plain_logs FIXTURES_REQUIRED pads_made)
endforeach()
add_test(NAME pads_plain_same COMMAND ${compare} ${p}_plain.log ${p}_plain_again.log)
add_test(NAME pads_detects_changed_byte COMMAND ${expect} 1 "the logs differ at frame 1001$" ${compare}
                                                ${p}_plain.log ${p}_changed.log)
set_tests_properties(pads_plain_same pads_detects_changed_byte PROPERTIES FIXTURES_REQUIRED pads_plain_logs)
# A pad file that ends while the game still reads, and a file that is none.
add_test(NAME pads_detects_end COMMAND ${expect} 1 "FAIL: .*the pad file has ended after 3000 reads" ${match}
                                       --players 1 --replay-pads ${p}_plain.pads)
add_test(NAME pads_detects_no_file COMMAND ${expect} 1 "FAIL: .* is no pad file" ${match} --replay-pads
                                           ${pads}/pause.txt)
set_tests_properties(pads_detects_end PROPERTIES FIXTURES_REQUIRED pads_made)

# Three different matches with random buttons (the first three of tests/dev_match/kinds.txt), recorded and replayed:
# each match must get its own reads back, so the two logs are the same.
set(kinds ${PROJECT_SOURCE_DIR}/tests/dev_match/kinds.txt)
add_test(NAME pads_kinds COMMAND ${match} --match-file ${kinds} --matches 3 --record-pads ${p}_kinds.pads
                                 --match-log ${p}_kinds_a.log)
add_test(NAME pads_kinds_replay COMMAND ${match} --match-file ${kinds} --matches 3 --replay-pads ${p}_kinds.pads
                                        --match-log ${p}_kinds_b.log)
set_tests_properties(pads_kinds PROPERTIES FIXTURES_SETUP pads_kinds_recorded FIXTURES_REQUIRED pads_no_files)
set_tests_properties(pads_kinds_replay PROPERTIES FIXTURES_SETUP pads_kinds_replayed
                                                  FIXTURES_REQUIRED pads_kinds_recorded)
add_test(NAME pads_kinds_same COMMAND ${compare} ${p}_kinds_a.log ${p}_kinds_b.log)
set_tests_properties(pads_kinds_same PROPERTIES FIXTURES_REQUIRED "pads_kinds_recorded;pads_kinds_replayed")

# Two default matches in a row: the second starts from the first one's seed and must play as the first, in every column
# but those that keep what the first match left (docs/GAME_CODE.md, "Two matches from one seed"). The control: the
# other columns differ.
add_test(NAME pads_two_matches COMMAND ${match} --matches 2 --match-log ${p}_two.log)
set_tests_properties(pads_two_matches PROPERTIES FIXTURES_SETUP pads_two FIXTURES_REQUIRED pads_no_files)
add_test(NAME pads_second_match COMMAND ${compare} ${p}_two.log ${p}_two.log --match 1 2
                                        --columns seed,phase,result,men,ring)
add_test(NAME pads_detects_second_match_rest COMMAND ${expect} 1 "the logs differ at frame 1$" ${compare}
                                                     ${p}_two.log ${p}_two.log --match 1 2)
set_tests_properties(pads_second_match pads_detects_second_match_rest PROPERTIES FIXTURES_REQUIRED pads_two)
# The same match with one player and without, nothing pressed in either: only --players differs, and the men differ from
# the first frame on (the player's man is no longer the computer's).
add_test(NAME pads_one_player COMMAND ${match} --players 1 --stop-after 300 --match-log ${p}_one.log)
add_test(NAME pads_no_player COMMAND ${match} --players 0 --stop-after 300 --match-log ${p}_none.log)
set_tests_properties(pads_one_player pads_no_player PROPERTIES FIXTURES_SETUP pads_players_logs
                                                               FIXTURES_REQUIRED pads_no_files)
add_test(NAME pads_detects_player COMMAND ${expect} 1 "the logs differ at frame 1$" ${compare} ${p}_none.log
                                          ${p}_one.log --columns men)
set_tests_properties(pads_detects_player PROPERTIES FIXTURES_REQUIRED pads_players_logs)

# Pad scripts: the pause menu opened and closed, and its restart. Their controls are the same checks with scripts that
# leave out a press: with A instead of Start the match is not paused, and without the last A, which confirms "yes", it
# does not start again. With one player only controller 1 may pause: the control presses Start on controller 2, and
# the match must not pause.
add_test(NAME pads_pause COMMAND ${expect} 0 "paused by controller 1 at frame 601" ${match} --pad-script
                                 ${pads}/pause.txt --stop-after 900)
add_test(NAME pads_restart COMMAND ${expect} 0 "started again at frame" ${match} --pad-script ${pads}/restart.txt
                                   --stop-after 1200)
file(WRITE ${p}_no_start.txt "# The pause script with A instead of Start.\n600 A\n700 A\n")
file(WRITE ${p}_no_yes.txt "# The restart script without the last A.\n600 START\n660 DDOWN\n700 A\n740 DUP\n")
set(check_fails ${expect} 1 "^expect_exit: FAIL, exit code 0 .expected 0.. no line matches")
add_test(NAME pads_detects_no_pause COMMAND ${check_fails} ${expect} 0 "paused by controller 1 at frame 601" ${match}
                                            --pad-script ${p}_no_start.txt --stop-after 900)
add_test(NAME pads_detects_no_restart COMMAND ${check_fails} ${expect} 0 "started again at frame" ${match} --pad-script
                                              ${p}_no_yes.txt --stop-after 1200)
# Going to another area also sets the match up again, which takes its phase back as a restart does; the program must
# name it a move. The bot with seed 21 walks backstage and back, which once was printed as two restarts: its control is
# that no restart is printed for it.
add_test(NAME pads_area COMMAND ${expect} 0 "moved from the ring .area 0. to backstage area 10 at frame" ${match}
                                --pad-bot 21 --stop-after 9100)
add_test(NAME pads_area_not_restart COMMAND ${check_fails} ${expect} 0 "started again" ${match} --pad-bot 21
                                            --stop-after 9100)
# (A test's own FAIL_REGULAR_EXPRESSION would be replaced by the sanitizer pattern that CMakeLists.txt gives every
# test, so "must not print" is checked with check_fails.)
add_test(NAME pads_other_pad COMMAND ${check_fails} ${expect} 0 "paused by" ${match} --players 1 --pad-script
                                     ${pads}/other_pad.txt --stop-after 900)
add_test(NAME pads_detects_other_pad COMMAND ${expect} 0 "paused by controller 2" ${match} --players 2 --pad-script
                                             ${pads}/other_pad.txt --stop-after 900)

# --players: who plays each man, as the game sees it at the first frame; the controls are the computer's match and
# wrong commands.
add_test(NAME pads_players COMMAND ${expect} 0 "man 1 controller 1; man 2 controller 2;" ${match} --players 2
                                   --stop-after 2)
add_test(NAME pads_players_none COMMAND ${expect} 0 "man 1 the computer; man 2 the computer;" ${match} --stop-after 2)
add_test(NAME pads_detects_empty_place COMMAND ${expect} 1 "--players 3, and place 3 has no wrestler" ${match}
                                               --players 3)
add_test(NAME pads_detects_script_and_bot COMMAND ${expect} 1 "one of them at most" ${match} --pad-bot 1 --pad-script
                                                  ${pads}/pause.txt)
add_test(NAME pads_detects_bot_without_player COMMAND ${expect} 1 "--players 0 has none" ${match} --players 0
                                                      --pad-bot 1)
file(WRITE ${p}_wrong.txt "# A button that the N64's controller does not have.\n600 START\n700 A+JUMP\n")
add_test(NAME pads_detects_script_button COMMAND ${expect} 1 "line 3: .JUMP. is no button" ${match} --pad-script
                                                 ${p}_wrong.txt)
add_test(NAME pads_detects_script_line COMMAND ${expect} 1 "line 2: a line is FRAME INPUTS" ${match} --pad-script
                                               ${pads}/make_pads.py)

get_property(pad_tests DIRECTORY PROPERTY TESTS)
list(FILTER pad_tests INCLUDE REGEX "^pads_")
set_tests_properties(${pad_tests} PROPERTIES SKIP_RETURN_CODE 77)
