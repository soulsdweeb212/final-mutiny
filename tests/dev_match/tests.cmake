# The developer match (src/dev/dev_match.c): whole matches of the game's own code, without its menus, most of them
# without a window; the last tests are about the window. CMakeLists.txt includes this file. All but the first two tests
# need the ROM, and end with 77 (skipped) without it. The logs that they write are made from the game's data, so they
# stay in the build folder.
set(expect ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/expect_exit.py)
# The developer match's program, final-mutiny-match; a build without game code (CI) has only final-mutiny, which
# refuses the match.
if(TARGET final-mutiny-match)
    set(match_program final-mutiny-match)
else()
    set(match_program final-mutiny)
endif()
# An option without its name must not take the next option for it.
add_test(NAME dev_match_no_name COMMAND ${match_program} --dev-match --headless --match-log --res-log)
set_tests_properties(dev_match_no_name PROPERTIES PASS_REGULAR_EXPRESSION "--match-log: a name must follow")
if(NOT TARGET fm_match)
    add_test(NAME dev_match_not_built COMMAND ${match_program} --dev-match --headless)
    set_tests_properties(dev_match_not_built PROPERTIES PASS_REGULAR_EXPRESSION "this build has no match")
    return()
endif()
set(match $<TARGET_FILE:final-mutiny-match> --dev-match --headless)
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

# The draw switches (src/draw_switches.h; tests/dev_match/draw_switches.py says what each check looks at): two matches
# without them, and the same two with each draw group hidden, with the HUD hidden and with everything hidden. The switch
# must hide its part in every frame, and the match must go as without it. For the HUD also a match in which the player
# opens the pause menu, which must stay.
set(draw_switches ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/draw_switches.py)
set(paused ${match} --players 1 --pad-script ${PROJECT_SOURCE_DIR}/tests/pads/pause.txt --stop-after 800)
function(dev_match_draw name base)
    add_test(NAME dev_match_${name} COMMAND ${ARGN})
    set_tests_properties(dev_match_${name} PROPERTIES SKIP_RETURN_CODE 77 FIXTURES_REQUIRED ${base})
    if(FM_SANITIZE)
        set_tests_properties(dev_match_${name} PROPERTIES TIMEOUT 120)
    endif()
endfunction()
foreach(base base base-paused)
    set(matches ${match} --match-file ${twice})
    if(base STREQUAL "base-paused")
        set(matches ${paused})
    endif()
    add_test(NAME dev_match_draw_${base} COMMAND ${draw_switches} ${base} ${log}_draw_${base} --run ${matches})
    set_tests_properties(dev_match_draw_${base} PROPERTIES SKIP_RETURN_CODE 77 FIXTURES_SETUP dev_match_draw_${base})
endforeach()
foreach(group 0 1 2 3 4 5 6)
    dev_match_draw(hide_group_${group} dev_match_draw_base ${draw_switches} ${group} ${log}_hide_group_${group}
                   ${log}_draw_base --run ${match} --match-file ${twice})
endforeach()
dev_match_draw(hide_hud dev_match_draw_base ${draw_switches} hud ${log}_hide_hud ${log}_draw_base
               --run ${match} --match-file ${twice})
dev_match_draw(hide_hud_paused dev_match_draw_base-paused ${draw_switches} hud ${log}_hide_hud_paused
               ${log}_draw_base-paused --run ${paused})
dev_match_draw(hide_all dev_match_draw_base ${draw_switches} all ${log}_hide_all ${log}_draw_base
               --run ${match} --match-file ${twice})
# The controls: another group hidden than the one asked for, nodes that stay hidden in the game, and a frame with
# everything hidden that sends no graphics task, so that the port draws no picture and F1's menu would be gone.
dev_match_draw(detects_wrong_group dev_match_draw_base ${expect} 1 "FAIL: group 3 is still drawn at match 1 frame"
               ${draw_switches} 3 ${log}_hide_wrong_group ${log}_draw_base
               --run ${match} --match-file ${twice} --fault hide-other-group)
dev_match_detects(kept_hidden "the draw switches left [0-9]+ nodes hidden" --hide-group 3 --fault keep-hidden
                  --match-file ${twice})
dev_match_draw(detects_no_empty_picture dev_match_draw_base ${expect} 1
               "dev-match: FAIL: .*the game goes on without drawing a frame" ${draw_switches} all
               ${log}_hide_no_empty ${log}_draw_base --run ${match} --match-file ${twice} --fault no-empty-picture)

if(NOT WIN32)
    # A file of matches can also be a pipe, which can be read only once.
    add_test(NAME dev_match_pipe COMMAND ${expect} 0 "passed: 2 matches" sh -c "cat '${twice}' | \"$@\"" sh
                                         ${match} --match-file /dev/stdin)
    # The options that write a file leave every file alone that is not an older log of their own. POSIX only, as the
    # test above: it makes symbolic links and files without the right to read or write, and writes to /dev/null.
    add_test(NAME dev_match_keeps_files COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/keeps_files.py
                                                ${log}_files ${match})
    set_tests_properties(dev_match_pipe dev_match_keeps_files PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The players and their pads.
include(${PROJECT_SOURCE_DIR}/tests/pads/tests.cmake)

# The match in its window (src/dev/match_window.cpp). No window shows: SDL's offscreen driver draws without a screen.
if(NOT FM_BUILD_HELLO)
    add_test(NAME dev_match_no_window COMMAND final-mutiny-match --dev-match)
    set_tests_properties(dev_match_no_window PROPERTIES PASS_REGULAR_EXPRESSION "this build has no window")
    return()
endif()
# With --players 0: a window has one player otherwise, and these matches are the computer's against itself, as
# without a window.
set(window $<TARGET_FILE:final-mutiny-match> --dev-match --players 0)
set(look ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/window.py)
# Adds the test dev_match_window_NAME. The window tests run one at a time: they share the program's settings file. In
# the asan preset they run without LeakSanitizer, as the viewer's do: the graphics driver keeps a few blocks to the end.
function(dev_match_window name)
    add_test(NAME dev_match_window_${name} COMMAND ${ARGN})
    set_tests_properties(dev_match_window_${name} PROPERTIES SKIP_RETURN_CODE 77 RESOURCE_LOCK dev_match_window
        ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;ASAN_OPTIONS=detect_leaks=0")
endfunction()

# The same two matches as dev_match_log, in the window at full speed: the same log. The control is another seed's.
dev_match_window(log ${window} --full-speed --match-file ${twice} --match-log ${log}_window.log)
set_tests_properties(dev_match_window_log PROPERTIES
    FIXTURES_SETUP dev_match_window_log FIXTURES_REQUIRED dev_match_window_no_log)
add_test(NAME dev_match_window_old_log COMMAND ${CMAKE_COMMAND} -E rm -f ${log}_window.log)
set_tests_properties(dev_match_window_old_log PROPERTIES FIXTURES_SETUP dev_match_window_no_log)
dev_match_window(same_match ${compare} ${log}_a.log ${log}_window.log)
dev_match_window(detects_seed ${expect} 1 "the logs differ at frame" ${compare} ${log}_c.log ${log}_window.log
                              --match 1 1)
set_tests_properties(dev_match_window_same_match dev_match_window_detects_seed PROPERTIES
    FIXTURES_REQUIRED "dev_match_logs;dev_match_window_log")

# With one player, the window's controllers tell the game which of them are plugged in: here the keyboard's controller 1
# (or 1 and the next ones, where game pads are plugged in), not all four, as the game sees it a few frames on. The
# control is the window without a player, where the game keeps all four and nothing is said.
set(plugged "the game counts controllers 1( 2)?( 3)? as plugged in from frame")
dev_match_window(plugged ${expect} 0 "${plugged}" $<TARGET_FILE:final-mutiny-match> --dev-match --players 1 --full-speed
                         --stop-after 30)
dev_match_window(detects_plugged ${expect} 1 "^expect_exit: FAIL, exit code 0 .expected 0.. no line matches"
                                 ${expect} 0 "${plugged}" ${window} --full-speed --stop-after 30)

# The matches of every kind in the window, each left after 200 frames: the sanitizers make the drawing slow.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/kinds.txt)
file(READ ${CMAKE_CURRENT_LIST_DIR}/kinds.txt kinds)
string(REGEX REPLACE "leave-after=[0-9]+" "leave-after=200" kinds "${kinds}")
file(WRITE ${log}_window_kinds.txt "${kinds}")
dev_match_window(kinds ${window} --full-speed --match-file ${log}_window_kinds.txt)
if(FM_SANITIZE)
    # The sanitizers make the drawing slow. These two took 99 and 134 seconds while LibUltraShip's interpreter was built
    # without optimisation (cmake/libultraship.cmake), 22 and 25 with it: the limits keep it so.
    set_tests_properties(dev_match_window_log dev_match_window_kinds PROPERTIES TIMEOUT 80)
endif()

# A window that is held for longer than the watchdog waits does not set it off, and the clock starts again after it. The
# control holds the game instead.
dev_match_window(hold ${expect} 0 "the clock started again [1-9]" ${window} --hold 12000 --stop-after 60)
dev_match_window(detects_hang ${expect} 1 "the game hangs: no new frame for" ${window} --hold 20000 --fault hold
                              --stop-after 60)

# Frames captured with the window and without it. The control is the first frame, whose picture is all white.
dev_match_window(capture ${look} capture ${log}_capture ${window} --full-speed)
dev_match_window(detects_white ${expect} 1 "FAIL: the picture of frame 1 shows something" ${look}
                               capture-white ${log}_capture ${window} --full-speed)
# A frame that the match never comes to, and a list that is none.
dev_match_window(detects_no_frame ${expect} 1 "ended before the last frame that was to be captured" ${window}
                                  --full-speed --stop-after 20 --capture ${CMAKE_BINARY_DIR} --capture-frames 21)
dev_match_window(detects_list ${expect} 1 "\"3,2-1\" is no list of frames" ${window} --capture ${CMAKE_BINARY_DIR}
                              --capture-frames 3,2-1)

# 60 pictures a second (src/frame_blend.h), asked for by the hidden --frame-rate 60 at full speed: a picture halfway
# between every two frames, nearly all of them blended, and the two matches' log the same as without a window, so the
# halfway pictures change nothing in the game. The control asks for 30. On Windows too: there LibUltraShip draws with
# DirectX 11 (DXGI's pacing), elsewhere with OpenGL.
dev_match_window(sixty ${look} sixty ${log}_sixty ${window} --full-speed --frame-rate 60 --match-file ${twice})
set_tests_properties(dev_match_window_sixty PROPERTIES FIXTURES_SETUP dev_match_window_sixty)
dev_match_window(sixty_same_match ${compare} ${log}_a.log ${log}_sixty/match.log)
set_tests_properties(dev_match_window_sixty_same_match PROPERTIES
    FIXTURES_REQUIRED "dev_match_logs;dev_match_window_sixty")
dev_match_window(detects_thirty ${expect} 1 "FAIL: a picture halfway between every two frames" ${look} sixty-off
                                ${log}_sixty_off ${window} --full-speed --frame-rate 30 --stop-after 30)
if(FM_SANITIZE)
    set_tests_properties(dev_match_window_sixty PROPERTIES TIMEOUT 120)
endif()

# Without a screen, or without OpenGL for it, the program says what to do and ends with 77: so on such a machine the
# window tests are skipped rather than failed. The control is a fault of the program's own, which must still fail where
# the program plays in its window: a link to it in a folder without LibUltraShip's f3d.o2r. SDL_VIDEO_DRIVER=none takes
# the screen away only from SDL: on Windows the program then draws with DirectX 11 in a window of LibUltraShip's own,
# and the match plays on, so the first test is not for Windows.
if(NOT WIN32)
    dev_match_window(no_screen ${look} no-screen ${log}_no_screen ${window})
    set_tests_properties(dev_match_window_no_screen PROPERTIES
        ENVIRONMENT "SDL_VIDEO_DRIVER=none;ASAN_OPTIONS=detect_leaks=0")
endif()
dev_match_window(detects_no_archive ${look} no-archive ${log}_no_archive ${window})

# The draw switches in the picture (window.py's draw-switches says what it checks): one frame in the fight, with each
# draw group, the HUD and everything hidden, and with everything but each group hidden. The control hides nothing.
dev_match_window(draw_switches ${look} draw-switches ${log}_draw_switches ${window} --full-speed)
dev_match_window(detects_no_hiding ${expect} 1 "FAIL: hiding group 0 changed 0 pixels" ${look} draw-switches-ignored
                                   ${log}_no_hiding ${window} --full-speed --fault ignore-switches)
if(FM_SANITIZE)
    set_tests_properties(dev_match_window_draw_switches PROPERTIES TIMEOUT 900)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Only a match without a window keeps to one processor core. Each control is a match that does the other.
    dev_match_window(all_cores ${look} all-cores ${log}_cores ${window})
    dev_match_window(detects_one_core ${expect} 1 "FAIL: every thread may use the cores" ${look} all-cores ${log}_cores
                                      ${window} --fault one-core)
    dev_match_window(headless_one_core ${look} one-core ${log}_cores ${match})
    # Closing the window ends the program. The control is a program without a window, which the signal kills.
    dev_match_window(close ${look} close ${log}_close ${window})
    dev_match_window(detects_no_close ${expect} 1 "FAIL: exit code -15" ${look} close ${log}_close ${match})

    # The Match Inspector (src/dev/match_inspector.h), shown by a settings file of its own in $SHIP_HOME, which
    # LibUltraShip reads on Linux only: it shows in every picture and reads the match in each, and the two matches' log
    # is the same as without a window, so it only reads. The control is a settings file that does not show it.
    dev_match_window(inspector ${look} inspector ${log}_inspector ${window} --full-speed --match-file ${twice})
    set_tests_properties(dev_match_window_inspector PROPERTIES FIXTURES_SETUP dev_match_window_inspector)
    dev_match_window(inspector_same_match ${compare} ${log}_a.log ${log}_inspector/match.log)
    set_tests_properties(dev_match_window_inspector_same_match PROPERTIES
        FIXTURES_REQUIRED "dev_match_logs;dev_match_window_inspector")
    dev_match_window(detects_hidden_inspector ${expect} 1 "FAIL: the Match Inspector showed in every picture" ${look}
                                              inspector-hidden ${log}_inspector_hidden ${window} --full-speed
                                              --stop-after 30)
    # The Player Console (src/dev/player_console.h), in the same way.
    dev_match_window(player_console ${look} player-console ${log}_player_console ${window} --full-speed
                                    --match-file ${twice})
    set_tests_properties(dev_match_window_player_console PROPERTIES FIXTURES_SETUP dev_match_window_player_console)
    dev_match_window(player_console_same_match ${compare} ${log}_a.log ${log}_player_console/match.log)
    set_tests_properties(dev_match_window_player_console_same_match PROPERTIES
        FIXTURES_REQUIRED "dev_match_logs;dev_match_window_player_console")
    dev_match_window(detects_hidden_player_console ${expect} 1 "FAIL: the Player Console showed in every picture"
                                                   ${look} player-console-hidden ${log}_player_console_hidden ${window}
                                                   --full-speed --stop-after 30)
    # Its log against the men's records at each frame's end (--men-log): every new animation of a man must have a start
    # in the log, and each start must name the animation he had. The controls are a run in which the window hears of no
    # start (--fault anim-hook), the good run's log without one of them, and that log as the game would give it if it
    # told of a start only after it had noted the new animation.
    set(player_log ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/player_log.py)
    dev_match_window(player_log ${player_log} ${log}_player_log --run ${window} --full-speed --match-file ${twice})
    set_tests_properties(dev_match_window_player_log PROPERTIES FIXTURES_SETUP dev_match_window_player_log)
    dev_match_window(detects_unheard_animations ${expect} 1 "FAIL: no animation start heard" ${player_log}
                                                ${log}_player_log_unheard --run ${window} --full-speed
                                                --stop-after 200 --fault anim-hook)
    dev_match_window(detects_missing_start ${expect} 1 "FAIL: frame [0-9]+ man [0-3]: animation 0x.... without a start"
                                           ${player_log} ${log}_player_log --drop 7)
    dev_match_window(detects_late_hook ${expect} 1 "FAIL: frame [0-9]+ man [0-3]: animation 0x.... replaced 0x...."
                                       ${player_log} ${log}_player_log --late)
    set_tests_properties(dev_match_window_detects_missing_start dev_match_window_detects_late_hook PROPERTIES
        FIXTURES_REQUIRED dev_match_window_player_log)
    # The inspector's pause: the step command lets the match run 100 frames, then holds it until the program is asked to
    # end. The control does not pause, so the match runs on to its end. Linux only: the check ends the held program by a
    # signal (SIGTERM, which SDL turns into the window's close), and on Windows Python's send_signal is TerminateProcess.
    dev_match_window(pause ${look} pause ${log}_pause ${window} --window-command "step 100" --stop-after 400)
    dev_match_window(detects_no_pause ${expect} 1 "FAIL: the match holds at frame" ${look} pause ${log}_pause
                                      ${window} --window-command "slowmo 1" --stop-after 150)
    if(FM_SANITIZE)
        set_tests_properties(dev_match_window_inspector dev_match_window_player_console dev_match_window_player_log
            PROPERTIES TIMEOUT 120)
    endif()
    # F1's "Hide the HUD" from a settings file of its own: the HUD is hidden at the N64's speed, and not in a run at full
    # speed, as the tests' are, whose pictures a player's settings must not change. Each control is the other way round.
    dev_match_window(hud_setting ${look} hud-setting ${log}_hud_setting ${window} --stop-after 60)
    dev_match_window(detects_hud_shown ${expect} 1 "FAIL: the HUD was hidden in some frames" ${look} hud-setting-off
                                       ${log}_hud_shown ${window} --stop-after 60)
    dev_match_window(hud_setting_test_run ${look} hud-setting-test-run ${log}_hud_test_run ${window} --full-speed
                                          --stop-after 60)
    dev_match_window(detects_hud_hidden ${expect} 1 "FAIL: the HUD was hidden in no frame" ${look}
                                        hud-setting-test-run ${log}_hud_hidden ${window} --stop-after 60)
    if(NOT FM_SANITIZE)
        # The N64's speed, for ten seconds (the sanitizers make the drawing too slow for it). The control does not wait.
        dev_match_window(speed ${look} speed ${log}_speed ${window} --stop-after 300)
        dev_match_window(detects_full_speed ${expect} 1 "FAIL: the speed is 60 retraces a second" ${look} speed
                                            ${log}_speed ${window} --stop-after 300 --full-speed)
        # The Match Inspector's slow motion 2, for ten seconds: 30 retraces a second. The control is the normal speed.
        # Linux only, as the speed test above has been since the window came (64efbb9): it shares that test's check,
        # window.py's check_speed, and has not been tried on Windows.
        dev_match_window(slow_motion ${look} slow-motion ${log}_slow ${window} --stop-after 150
                                     --window-command "slowmo 2")
        dev_match_window(detects_normal_speed ${expect} 1 "FAIL: the speed is 30 retraces a second" ${look}
                                              slow-motion ${log}_slow ${window} --stop-after 150
                                              --window-command "slowmo 1")
        # F1's Frame rate setting at 60, from a settings file of its own, at the N64's speed for ten seconds: the
        # halfway pictures, and the game's speed the same as at 30. The control is the setting at 30.
        dev_match_window(sixty_setting ${look} sixty-setting ${log}_sixty_setting ${window} --stop-after 300)
        dev_match_window(detects_setting_30 ${expect} 1 "FAIL: a picture halfway between every two frames" ${look}
                                            sixty-setting-30 ${log}_sixty_setting_30 ${window} --stop-after 60)
        # The program's own crash report, with the functions, also with a window.
        dev_match_window(crash ${expect} -11 "Where: frame 101, " ${window} --full-speed --fault crash)
    endif()
endif()
