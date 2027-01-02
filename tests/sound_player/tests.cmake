# The Sound Player (src/dev/sound_player.cpp) in a window run of the boot: tests/sound_player/check.py says what each
# kind checks. CMakeLists.txt includes this file where final-mutiny has its window. Linux only: the window shows nowhere
# (SDL's offscreen driver) and makes no sound (SDL's dummy driver). The window tests run one at a time, as they share
# the program's settings file. In the asan preset they run without LeakSanitizer: the graphics driver keeps a few blocks
# to the end.
set(sound_player_check ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/check.py)
set(sound_player_dir ${CMAKE_BINARY_DIR}/sound_player)
add_test(NAME sound_player_window COMMAND ${sound_player_check} play ${sound_player_dir} $<TARGET_FILE:final-mutiny>
                                          --dev-boot 1620 --full-speed)
add_test(NAME sound_player_window_detects_song_hold COMMAND ${sound_player_check} song-hold ${sound_player_dir}
                                                            $<TARGET_FILE:final-mutiny> --dev-boot 1620 --full-speed)
# The window shown, with a jingle that the song table leaves out; the game the same with the window shown and hidden,
# up to the match of the attract demo (overlay 4 loads at frame 5082); and the control of that, in which the shown
# window plays a song.
add_test(NAME sound_player_window_names COMMAND ${sound_player_check} names ${sound_player_dir}
                                                $<TARGET_FILE:final-mutiny> --dev-boot 1000 --full-speed)
add_test(NAME sound_player_window_shown COMMAND ${sound_player_check} shown-unused ${sound_player_dir}
                                                $<TARGET_FILE:final-mutiny> --dev-boot 5120 --full-speed)
add_test(NAME sound_player_window_detects_change
         COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/expect_exit.py 1 "^FAIL: the sound log changed"
                 ${sound_player_check} shown-song ${sound_player_dir} $<TARGET_FILE:final-mutiny> --dev-boot 1620
                 --full-speed)
set_tests_properties(sound_player_window sound_player_window_detects_song_hold sound_player_window_names
                     sound_player_window_shown sound_player_window_detects_change PROPERTIES
    SKIP_RETURN_CODE 77 TIMEOUT 600 RESOURCE_LOCK dev_match_window
    ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy;ASAN_OPTIONS=detect_leaks=0")
