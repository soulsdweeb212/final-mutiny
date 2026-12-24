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
# The menus (overlay 3) and on (tests/dev_boot/route.py checks the order and the frames of the overlay loads, and the
# error log). Without a button pressed, the title's wait runs out, the menus load and start the attract demo, a match.
set(route ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/route.py)
set(route_dir ${CMAKE_BINARY_DIR}/dev_boot_route)
add_test(NAME dev_boot_menus COMMAND ${route} idle ${route_dir} $<TARGET_FILE:final-mutiny-boot> --dev-boot 5100
                                     --headless)
# Route 1 from the title through the menus into a match: Exhibition, Single Match, 1P vs CPU, The Rock against The Rock,
# the versus screen (overlays 1 and 2 again) and the match (overlay 4). Its control drops one press, so the menus lag
# behind and the check must find it.
add_test(NAME dev_boot_route COMMAND ${route} route1 ${route_dir} $<TARGET_FILE:final-mutiny-boot> --dev-boot 5200
                                     --headless)
add_test(NAME dev_boot_route_detects_missing_press COMMAND ${route} route1-no-a ${route_dir}
                                     $<TARGET_FILE:final-mutiny-boot> --dev-boot 5200 --headless)
# The second control: two more presses pick other wrestlers; the overlays load at the same frames, and the check must
# find the other resources.
add_test(NAME dev_boot_route_detects_other_wrestlers COMMAND ${route} route1-other ${route_dir}
                                     $<TARGET_FILE:final-mutiny-boot> --dev-boot 5200 --headless)
# Route 2 into the Smackdown Mall: R, R to Commissioner and A on Smackdown Mall load overlay 5 and show the Mall's menu.
# Its control leaves out the first R, so overlay 5 does not load and the check must find it.
add_test(NAME dev_boot_route2 COMMAND ${route} route2 ${route_dir} $<TARGET_FILE:final-mutiny-boot> --dev-boot 5280
                                      --headless)
add_test(NAME dev_boot_route2_detects_missing_press COMMAND ${route} route2-no-r ${route_dir}
                                      $<TARGET_FILE:final-mutiny-boot> --dev-boot 5280 --headless)
# Route 3 on through the Mall's Superstar Options to Clone a Superstar, overlay 5's wrestler screen. Its control leaves
# out the press down, so the A opens Edit a Superstar and the check must find the other resources.
add_test(NAME dev_boot_route3 COMMAND ${route} route3 ${route_dir} $<TARGET_FILE:final-mutiny-boot> --dev-boot 5520
                                      --headless)
add_test(NAME dev_boot_route3_detects_other_screen COMMAND ${route} route3-other ${route_dir}
                                      $<TARGET_FILE:final-mutiny-boot> --dev-boot 5520 --headless)
set_tests_properties(dev_boot dev_boot_menus dev_boot_route dev_boot_route_detects_missing_press
                     dev_boot_route_detects_other_wrestlers dev_boot_route2 dev_boot_route2_detects_missing_press
                     dev_boot_route3 dev_boot_route3_detects_other_screen
                     PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
