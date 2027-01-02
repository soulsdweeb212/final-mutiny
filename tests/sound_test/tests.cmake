# The Sound Test (src/dev/sound_test.cpp) in a window run of the boot: tests/sound_test/check.py says what it checks.
# CMakeLists.txt includes this file where final-mutiny has its window. Linux only: the window shows nowhere (SDL's
# offscreen driver) and makes no sound (SDL's dummy driver); the sound is looked at in a file. The control plays the
# sample at volume 0, which the check must report. The window tests run one at a time. In the asan preset they run
# without LeakSanitizer, as the graphics driver keeps blocks that the program cannot free.
set(sound_test_check ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/check.py)
set(sound_test_dir ${CMAKE_BINARY_DIR}/sound_test)
set(sound_test_environment "SDL_VIDEO_DRIVER=offscreen;SDL_AUDIO_DRIVER=dummy")
if(FM_SANITIZE)
    list(APPEND sound_test_environment "ASAN_OPTIONS=detect_leaks=0")
endif()
add_test(NAME sound_test_window COMMAND ${sound_test_check} play ${sound_test_dir}/play $<TARGET_FILE:final-mutiny>)
add_test(NAME sound_test_window_detects_silence
         COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/expect_exit.py 1
                 "^FAIL: the Sound Test's sample is not in the sound" ${sound_test_check} silence
                 ${sound_test_dir}/silence $<TARGET_FILE:final-mutiny>)
set_tests_properties(sound_test_window sound_test_window_detects_silence PROPERTIES
    SKIP_RETURN_CODE 77 TIMEOUT 600 RESOURCE_LOCK dev_match_window ENVIRONMENT "${sound_test_environment}")
