# The flash save's byte order under the game's own code (tests/save_order/main.c says what it checks). It links the
# boot's game files and variables as final-mutiny-boot does (cmake/boot.cmake), with its own main. CMakeLists.txt
# includes this file when the boot is built. It needs the ROM, so CTest reports it as skipped without one (exit 77).
add_library(save_order_game OBJECT tests/save_order/save_order_game.c)
fm_game_code(save_order_game)
target_include_directories(save_order_game PRIVATE src)
target_compile_options(save_order_game PRIVATE ${FM_GAME_WARNINGS})
add_executable(save_order tests/save_order/main.c $<TARGET_OBJECTS:save_order_game>
    $<TARGET_OBJECTS:fm_match_game> $<TARGET_OBJECTS:fm_boot_game> $<TARGET_OBJECTS:fm_boot_vars>)
fm_strict(save_order)
target_link_options(save_order PRIVATE ${fm_boot_vars_link})
target_link_libraries(save_order PRIVATE fm_core $<$<PLATFORM_ID:Linux>:m>)
add_test(NAME save_order COMMAND save_order)
set_tests_properties(save_order PROPERTIES SKIP_RETURN_CODE 77)
# Each control plants what the port did before step 17, which the test must find.
add_test(NAME save_order_unturned-page COMMAND save_order unturned-page)
set_tests_properties(save_order_unturned-page PROPERTIES SKIP_RETURN_CODE 77
    PASS_REGULAR_EXPRESSION "FAIL: page 0x0 \\+0x2 \\(number\\) is 0x40, the N64's is 0x4000")
add_test(NAME save_order_unturned-rows COMMAND save_order unturned-rows)
set_tests_properties(save_order_unturned-rows PROPERTIES SKIP_RETURN_CODE 77
    PASS_REGULAR_EXPRESSION "FAIL: run block \\+0x14 \\(row 0's first code\\) is 0x500, the N64's is 0x5")
