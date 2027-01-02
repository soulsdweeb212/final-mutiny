# The developer boot (src/dev/dev_boot.c): the game from its main loop, without a window. CMakeLists.txt includes this
# file. The runs need the ROM and end with 77 (skipped) without it.
set(expect ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/expect_exit.py)
# Each program runs its own mode: the match program says where the boot is, and the whole game where the match is.
# Without game code (CI), final-mutiny only checks the ROM and says so.
if(NOT FM_GAME_CODE)
    add_test(NAME dev_boot_not_built COMMAND final-mutiny --dev-boot 10 --headless)
    set_tests_properties(dev_boot_not_built PROPERTIES
        PASS_REGULAR_EXPRESSION "--dev-boot: this build has no game code")
    return()
endif()
add_test(NAME dev_boot_other_program COMMAND final-mutiny-match --dev-boot 10 --headless)
set_tests_properties(dev_boot_other_program PROPERTIES PASS_REGULAR_EXPRESSION "final-mutiny, built beside it")
if(NOT TARGET fm_boot_game)
    return()
endif()
add_test(NAME dev_match_other_program COMMAND final-mutiny --dev-match --headless)
set_tests_properties(dev_match_other_program PROPERTIES PASS_REGULAR_EXPRESSION "final-mutiny-match, built beside it")
set(boot $<TARGET_FILE:final-mutiny> --dev-boot)
add_test(NAME dev_boot_match_option COMMAND final-mutiny --dev-boot 10 --headless --seed 3)
set_tests_properties(dev_boot_match_option PROPERTIES PASS_REGULAR_EXPRESSION "the others are the developer match's")

# 3,000 frames from the boot: the logos, the intro and the title (overlays 1 and 2), as the N64 runs them without a
# button pressed.
add_test(NAME dev_boot COMMAND ${boot} 3000 --headless)
# The menus (overlay 3) and on: tests/dev_boot/route.py checks the order and the frames of the overlay loads, the error
# log, and, against Project64's recording of the same route, the game's seed at every frame and the resources it loads
# from overlay 3's load to the end of the recording, each at its frame. Each run goes a few frames past that end.
# Without a button pressed, the title's wait runs out, the menus load and start the attract demo, a match.
set(route ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/route.py)
set(route_dir ${CMAKE_BINARY_DIR}/dev_boot_route)
add_test(NAME dev_boot_menus COMMAND ${route} idle ${route_dir} $<TARGET_FILE:final-mutiny> --dev-boot 5280
                                     --headless)
# Route 1 from the title through the menus into a match: Exhibition, Single Match, 1P vs CPU, The Rock against The Rock,
# the versus screen (overlays 1 and 2 again) and the match (overlay 4). Its control drops one press, so the menus lag
# behind and the check must find it.
add_test(NAME dev_boot_route COMMAND ${route} route1 ${route_dir} $<TARGET_FILE:final-mutiny> --dev-boot 5460
                                     --headless)
add_test(NAME dev_boot_route_detects_missing_press COMMAND ${route} route1-no-a ${route_dir}
                                     $<TARGET_FILE:final-mutiny> --dev-boot 5460 --headless)
# The second control: two more presses pick other wrestlers; the overlays load at the same frames, and the check must
# find the other resources.
add_test(NAME dev_boot_route_detects_other_wrestlers COMMAND ${route} route1-other ${route_dir}
                                     $<TARGET_FILE:final-mutiny> --dev-boot 5460 --headless)
# The third control: route 1 as it is, checked as if its match's song came at Project64's frame (route.py's
# MUSIC_LATER): the frame check must find that one resource a frame late.
add_test(NAME dev_boot_route_detects_late_song COMMAND ${route} route1-no-lag ${route_dir}
                                     $<TARGET_FILE:final-mutiny> --dev-boot 5460 --headless)
# Route 2 into the Smackdown Mall: R, R to Commissioner and A on Smackdown Mall load overlay 5 and show the Mall's menu.
# Its control leaves out the first R, so overlay 5 does not load and the check must find it.
add_test(NAME dev_boot_route2 COMMAND ${route} route2 ${route_dir} $<TARGET_FILE:final-mutiny> --dev-boot 5280
                                      --headless)
add_test(NAME dev_boot_route2_detects_missing_press COMMAND ${route} route2-no-r ${route_dir}
                                      $<TARGET_FILE:final-mutiny> --dev-boot 5280 --headless)
# Route 3 on through the Mall's Superstar Options to Clone a Superstar, overlay 5's wrestler screen. Its control leaves
# out the press down, so the A opens Edit a Superstar and the check must find the other resources.
add_test(NAME dev_boot_route3 COMMAND ${route} route3 ${route_dir} $<TARGET_FILE:final-mutiny> --dev-boot 5520
                                      --headless)
add_test(NAME dev_boot_route3_detects_other_screen COMMAND ${route} route3-other ${route_dir}
                                      $<TARGET_FILE:final-mutiny> --dev-boot 5520 --headless)
# Single Play's Championship into its first match: the chapter's story (overlays 1 and 2), the rules (overlay 3 again),
# the versus screen and the match. Its control leaves out the R, so the A falls on Exhibition.
add_test(NAME dev_boot_championship COMMAND ${route} championship ${route_dir} $<TARGET_FILE:final-mutiny>
                                            --dev-boot 5780 --headless)
add_test(NAME dev_boot_championship_detects_missing_press COMMAND ${route} championship-no-r ${route_dir}
                                            $<TARGET_FILE:final-mutiny> --dev-boot 5780 --headless)
# Single Play's Survival into its first match: the arena's introduction (overlays 1 and 2) and the match. Its control
# leaves out the press down, so the A falls on Championship.
add_test(NAME dev_boot_survival COMMAND ${route} survival ${route_dir} $<TARGET_FILE:final-mutiny> --dev-boot 5780
                                        --headless)
add_test(NAME dev_boot_survival_detects_missing_press COMMAND ${route} survival-no-down ${route_dir}
                                        $<TARGET_FILE:final-mutiny> --dev-boot 5780 --headless)
# The round trip: route 1's match, ended from the pause menu (Quit Match, Yes: a draw), the menus again and a second
# match. Its control leaves out the press up, so the answer stays No and no second match starts.
add_test(NAME dev_boot_round_trip COMMAND ${route} round-trip ${route_dir} $<TARGET_FILE:final-mutiny>
                                          --dev-boot 6780 --headless)
add_test(NAME dev_boot_round_trip_detects_missing_press COMMAND ${route} round-trip-no-yes ${route_dir}
                                          $<TARGET_FILE:final-mutiny> --dev-boot 6780 --headless)
# Create-a-wrestler into a match: Create a Superstar, the editor's default choices saved, out of the Mall (overlays 1
# and 3), Exhibition, Single Match and on Superstar Select the new wrestler for both sides; the versus screen, the
# arena's opening view and the match. Its control leaves out the press down, so the A opens Edit a Superstar. Frame 5000
# draws the Mall's bars, whose lists load 4 vertices past their block (src/game_heap.c): the capture follows them too.
add_test(NAME dev_boot_create_wrestler COMMAND ${route} create_wrestler ${route_dir} $<TARGET_FILE:final-mutiny>
                                               --dev-boot 6925 --headless --capture ${route_dir}/create_wrestler_lists
                                               --capture-frames 5000)
add_test(NAME dev_boot_create_wrestler_detects_missing_press COMMAND ${route} create_wrestler-no-down ${route_dir}
                                               $<TARGET_FILE:final-mutiny> --dev-boot 6925 --headless)
# The Mall's other screens, each into its first screen: Edit a Superstar, the Shop and Data (the original's recording
# of Data has a Controller Pak, the port none, so only the screen's text differs). Their controls leave out the first R
# (overlay 5 does not load) or the press down (Superstar Options opens).
foreach(screen edit:r shop:down data:down)
    string(REPLACE ":" ";" screen ${screen})
    list(GET screen 0 name)
    list(GET screen 1 dropped)
    add_test(NAME dev_boot_mall_${name} COMMAND ${route} mall_${name} ${route_dir} $<TARGET_FILE:final-mutiny>
                                              --dev-boot 5140 --headless)
    add_test(NAME dev_boot_mall_${name}_detects_missing_press COMMAND ${route} mall_${name}-no-${dropped} ${route_dir}
                                              $<TARGET_FILE:final-mutiny> --dev-boot 5140 --headless)
    set_tests_properties(dev_boot_mall_${name} dev_boot_mall_${name}_detects_missing_press
                         PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# The attract demo against the original's recording (n64/run5_demo, made without the random number of each frame): as
# the routes, to 595 frames into the match, and the seeds before the menus as far as they are comparable and what the
# menus hand over to the match. Its control keeps the random number of each frame, so the seeds differ and the check
# must find it.
add_test(NAME dev_boot_demo COMMAND ${route} demo ${route_dir} $<TARGET_FILE:final-mutiny> --dev-boot 5677
                                    --headless)
add_test(NAME dev_boot_demo_detects_idle_randoms COMMAND ${route} demo-idle-randoms ${route_dir}
                                    $<TARGET_FILE:final-mutiny> --dev-boot 5677 --headless)
# A short soak run: 3,000 frames from the boot with random buttons on all four controllers (tests/dev_boot/soak.py),
# which must end with nothing in the error log. Its controls plant a stop by port_fatal and, without the sanitizers
# (whose report of the crash would fail any test here), a crash at frame 100: the check must find each.
set(soak ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/soak.py)
set(soak_dir ${CMAKE_BINARY_DIR}/dev_boot_soak)
add_test(NAME dev_boot_soak COMMAND ${soak} soak ${soak_dir} $<TARGET_FILE:final-mutiny> --dev-boot 3000
                                    --headless --random-pads 1)
add_test(NAME dev_boot_soak_detects_fatal COMMAND ${soak} soak-control ${soak_dir}/fatal
                                    $<TARGET_FILE:final-mutiny> --dev-boot 3000 --headless --random-pads 1
                                    --fault fatal)
set(soak_tests dev_boot_soak dev_boot_soak_detects_fatal)
if(NOT FM_SANITIZE)
    add_test(NAME dev_boot_soak_detects_crash COMMAND ${soak} soak-control ${soak_dir}/crash
                                        $<TARGET_FILE:final-mutiny> --dev-boot 3000 --headless --random-pads 1
                                        --fault crash)
    list(APPEND soak_tests dev_boot_soak_detects_crash)
endif()
set_tests_properties(dev_boot dev_boot_menus dev_boot_route dev_boot_route_detects_missing_press
                     dev_boot_route_detects_other_wrestlers dev_boot_route_detects_late_song
                     dev_boot_route2 dev_boot_route2_detects_missing_press
                     dev_boot_route3 dev_boot_route3_detects_other_screen
                     dev_boot_championship dev_boot_championship_detects_missing_press
                     dev_boot_survival dev_boot_survival_detects_missing_press
                     dev_boot_round_trip dev_boot_round_trip_detects_missing_press
                     dev_boot_create_wrestler dev_boot_create_wrestler_detects_missing_press
                     dev_boot_demo dev_boot_demo_detects_idle_randoms ${soak_tests}
                     PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
# Multi Play's other match kinds (tests/dev_boot/NAME.pads; route.py's docstring), each run into the match to the end of
# its recording: NAME:FRAMES. Each one's control leaves out the first press down, so the menus open another match kind
# and the check must find it.
foreach(kind tag:5880 handicap:5820 triple_threat:5780 cage:5680 ladder:5780 ironman:5780 guest_referee:5780
             royal_rumble:6280 king_of_the_ring:6680 pay_per_view:7400)
    string(REPLACE ":" ";" kind ${kind})
    list(GET kind 0 name)
    list(GET kind 1 frames)
    # Pay Per View's entrances draw a name plate at every frame from 6766 to 7361: the capture follows its display
    # lists, as the window's drawing does.
    set(capture "")
    if(name STREQUAL "pay_per_view")
        set(capture --capture ${route_dir}/pay_per_view_lists --capture-frames 6800,7100)
    endif()
    add_test(NAME dev_boot_multi_${name} COMMAND ${route} ${name} ${route_dir} $<TARGET_FILE:final-mutiny>
                                               --dev-boot ${frames} --headless ${capture})
    add_test(NAME dev_boot_multi_${name}_detects_missing_press COMMAND ${route} ${name}-no-down ${route_dir}
                                               $<TARGET_FILE:final-mutiny> --dev-boot ${frames} --headless)
    set_tests_properties(dev_boot_multi_${name} dev_boot_multi_${name}_detects_missing_press
                         PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# The save file (src/game_saves.c; tests/dev_boot/save_file.py says what each kind checks): a file that is not there,
# a damaged one, a wrestler saved and read back by a second run, Project64's .fla read in, and a write stopped half way.
# Each one's control must fail the check.
set(save_file ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/save_file.py)
set(save_file_dir ${CMAKE_BINARY_DIR}/dev_boot_save_file)
foreach(kind missing:missing-no-option damaged:damaged-whole-size round-trip:round-trip-fresh
             project64:project64-unturned atomic:atomic-no-fault)
    string(REPLACE ":" ";" kind ${kind})
    list(GET kind 0 name)
    list(GET kind 1 control)
    add_test(NAME dev_boot_save_${name} COMMAND ${save_file} ${name} ${save_file_dir} $<TARGET_FILE:final-mutiny>)
    add_test(NAME dev_boot_save_${control} COMMAND ${save_file} ${control} ${save_file_dir}
                                                   $<TARGET_FILE:final-mutiny>)
    set_tests_properties(dev_boot_save_${name} dev_boot_save_${control} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
endforeach()
# BOOT_LOGOS_END (src/dev/dev_boot.h), where the splash screen hands over to the game: the first frame with the Asmik Ace
# logo whole, the frame before it with the logo still fading in. The control checks one frame early, so it must fail.
# Each with an error log of its own: on Windows two runs cannot write one file at once.
add_test(NAME dev_boot_logos_end COMMAND ${boot} 320 --headless --logos-check
                                         --error-log ${CMAKE_BINARY_DIR}/dev_boot_logos_end_errors.log)
add_test(NAME dev_boot_logos_end_detects_early COMMAND ${boot} 320 --headless --logos-check --fault logos-end-early
                                                       --error-log ${CMAKE_BINARY_DIR}/dev_boot_logos_early_errors.log)
set_tests_properties(dev_boot_logos_end PROPERTIES SKIP_RETURN_CODE 77
                     PASS_REGULAR_EXPRESSION "BOOT_LOGOS_END 319 holds")
set_tests_properties(dev_boot_logos_end_detects_early PROPERTIES SKIP_RETURN_CODE 77
                     PASS_REGULAR_EXPRESSION "FAIL: frame 318: ")
# The splash screen in the boot's window (tests/dev_boot/splash.py says what each kind checks): the game the same with
# it and without it, its picture, the Boot setting, and the window closed during it. Each kind's control must fail the
# check. Linux only, as LibUltraShip reads the test's settings folder ($SHIP_HOME) there only.
if(FM_BUILD_HELLO AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(splash ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/splash.py)
    set(splash_dir ${CMAKE_BINARY_DIR}/dev_boot_splash)
    # The boot to overlay 3, the menus, which loads at frame 4167; the sanitizers make the drawing slow.
    set(splash_frames 4200)
    if(FM_SANITIZE)
        set(splash_frames 700)
    endif()
    foreach(kind "same|same-other-seed|the seed.log files are the same"
                 "picture|picture-no-splash|the splash's frame 147 is saved"
                 "setting|setting-wrong-name|gBootScreen 0: the splash does not show"
                 "closed|closed-late|the program says that the window was closed during the splash")
        string(REPLACE "|" ";" kind "${kind}")
        list(GET kind 0 name)
        list(GET kind 1 control)
        list(GET kind 2 message)
        add_test(NAME dev_boot_splash_${name}
                 COMMAND ${splash} ${name} ${splash_dir}/${name} $<TARGET_FILE:final-mutiny> ${splash_frames})
        add_test(NAME dev_boot_splash_${control}
                 COMMAND ${expect} 1 "^FAIL: ${message}" ${splash} ${control} ${splash_dir}/${control}
                         $<TARGET_FILE:final-mutiny> ${splash_frames})
        set_tests_properties(dev_boot_splash_${name} dev_boot_splash_${control} PROPERTIES SKIP_RETURN_CODE 77
                             TIMEOUT 600)
    endforeach()
    # The control of the hand-over itself: a splash that takes the JAKKS logo for the Asmik Ace logo.
    add_test(NAME dev_boot_splash_same-wrong-picture
             COMMAND ${expect} 1 "^FAIL: the window shows the game from frame 319" ${splash} same-wrong-picture
                     ${splash_dir}/same-wrong-picture $<TARGET_FILE:final-mutiny> ${splash_frames})
    set_tests_properties(dev_boot_splash_same-wrong-picture PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    # The boot's window in the asan preset: the game's drawing reads past some blocks of its heap, into the bytes that
    # follow each (src/game_heap.c). First to frame 1000 without a button: a zoomed picture of the intro at frame 889.
    # Then with controller 1 into the menus (tests/dev_boot/menu_texts.pads): a wide text. A sanitizer's report fails
    # them, as any test of CMakeLists.txt; in the other presets they only check that the window draws so far. The
    # graphics driver keeps some blocks, so LeakSanitizer stays off. The controls leave out the bytes that follow each
    # block (--fault heap-exact): AddressSanitizer must then report the read (tests/dev_boot/asan_read.py).
    set(window_boot $<TARGET_FILE:final-mutiny> --dev-boot 1000 --full-speed)
    set(window_menus $<TARGET_FILE:final-mutiny> --dev-boot 900 --full-speed
                     --pad-script ${CMAKE_CURRENT_LIST_DIR}/menu_texts.pads)
    set(window_asan_dir ${CMAKE_BINARY_DIR}/dev_boot_window_asan)
    file(MAKE_DIRECTORY ${window_asan_dir})
    set(window_asan_tests dev_boot_window_asan dev_boot_window_asan_menus)
    add_test(NAME dev_boot_window_asan COMMAND ${window_boot} --save-file ${window_asan_dir}/boot.flash
                                               --error-log ${window_asan_dir}/boot_errors.log)
    add_test(NAME dev_boot_window_asan_menus COMMAND ${window_menus} --error-log ${window_asan_dir}/menus_errors.log)
    if(FM_SANITIZE)
        set(asan_read ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/asan_read.py)
        add_test(NAME dev_boot_window_asan_detects_overread
                 COMMAND ${asan_read} ${window_boot} --fault heap-exact
                         --save-file ${window_asan_dir}/boot_exact.flash
                         --error-log ${window_asan_dir}/boot_exact_errors.log)
        add_test(NAME dev_boot_window_asan_menus_detects_overread
                 COMMAND ${asan_read} ${window_menus} --fault heap-exact
                         --error-log ${window_asan_dir}/menus_exact_errors.log)
        list(APPEND window_asan_tests dev_boot_window_asan_detects_overread
                                      dev_boot_window_asan_menus_detects_overread)
    endif()
    set_tests_properties(${window_asan_tests} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
        RESOURCE_LOCK dev_match_window
        ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;ASAN_OPTIONS=detect_leaks=0")
    # A Reset in the window (tests/dev_boot/reset.py says what each kind checks): the start after it is a plain start,
    # in the boot and in the developer match. Each kind's control, a Reset that starts nothing, must fail the check.
    set(reset ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/reset.py)
    set(reset_dir ${CMAKE_BINARY_DIR}/dev_boot_reset)
    foreach(kind same:final-mutiny match:final-mutiny-match)
        string(REPLACE ":" ";" kind ${kind})
        list(GET kind 0 name)
        list(GET kind 1 program)
        add_test(NAME dev_boot_reset_${name}
                 COMMAND ${reset} ${name} ${reset_dir}/${name} $<TARGET_FILE:${program}>)
        add_test(NAME dev_boot_reset_${name}-no-restart
                 COMMAND ${expect} 1 "^FAIL: the program starts again after the Reset, once" ${reset}
                         ${name}-no-restart ${reset_dir}/${name}-no-restart $<TARGET_FILE:${program}>)
        set_tests_properties(dev_boot_reset_${name} dev_boot_reset_${name}-no-restart PROPERTIES SKIP_RETURN_CODE 77
                             TIMEOUT 600 RESOURCE_LOCK dev_match_window)
    endforeach()
    # Route 1 in the window at 60 pictures a second (src/frame_blend.h), asked for by the hidden --frame-rate 60: the
    # route check passes as it does without a window, so the game is the original's with the halfway pictures too, and
    # the window drew them. The sanitizers make the drawing too slow for 5460 frames drawn twice.
    if(NOT FM_SANITIZE)
        add_test(NAME dev_boot_route_sixty COMMAND ${route} route1 ${route_dir}_sixty $<TARGET_FILE:final-mutiny>
                                           --dev-boot 5460 --full-speed --frame-rate 60)
        set_tests_properties(dev_boot_route_sixty PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600
            RESOURCE_LOCK dev_match_window
            ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy"
            PASS_REGULAR_EXPRESSION "halfway between frames, [1-9][0-9]* of them blended.*ok: route1: the overlays"
            FAIL_REGULAR_EXPRESSION "FAIL: ")
    endif()
endif()
