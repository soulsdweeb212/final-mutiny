# The developer boot (src/dev/dev_boot.c): the game from its main loop, without a window. CMakeLists.txt includes this
# file. The runs need the ROM and end with 77 (skipped) without it.
set(expect ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/expect_exit.py)
# Each program runs its own mode: the match program says where the boot is.
add_test(NAME dev_boot_other_program COMMAND final-mutiny --dev-boot 10 --headless)
set_tests_properties(dev_boot_other_program PROPERTIES PASS_REGULAR_EXPRESSION "final-mutiny-boot, built beside it")
if(NOT TARGET final-mutiny-boot)
    return()
endif()
set(boot $<TARGET_FILE:final-mutiny-boot> --dev-boot)
add_test(NAME dev_boot_match_option COMMAND final-mutiny-boot --dev-boot 10 --headless --seed 3)
set_tests_properties(dev_boot_match_option PROPERTIES PASS_REGULAR_EXPRESSION "the others are the developer match's")

# 3,000 frames from the boot: the logos, the intro and the title (overlays 1 and 2), as the N64 runs them without a
# button pressed.
add_test(NAME dev_boot COMMAND ${boot} 3000 --headless)
# On to the end of the title's wait, when the game loads overlay 3, the menus, which this program does not have: the run
# must stop there with its message, and end with 1 because it drew fewer frames than asked for.
add_test(NAME dev_boot_menus COMMAND ${expect} 1 "dev-boot: stopped at frame [0-9]+: the game loads overlay 3"
                                     $<TARGET_FILE:final-mutiny-boot> --dev-boot 10000 --headless)
set_tests_properties(dev_boot dev_boot_menus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
