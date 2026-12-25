# The test of the resources' byte order (main.c says what it checks), included by CMakeLists.txt. It is a program of its
# own: it takes the port's ROM reader, heap and src/res_convert.c, and the game files that read resources (the match
# program's, then those of overlays 1 and 2 that the developer boot adds, and overlay 5's readers of create-a-wrestler's
# tables), and defines the few variables that those use, so it needs neither the rest of the game nor LibUltraShip.
set(FM_RES_TEST_FILES
    main/bcopy main/bits_read main/bzero main/func_80003AB0 main/func_80003BD0 main/func_80003C94 main/func_80003D64
    main/func_800007D4 main/func_8000062C main/func_8000093C main/func_800063BC main/func_80007E40 main/func_80007F94
    main/func_800084E0 main/func_80008594 main/func_80008AEC main/func_8000AFD4 main/func_8000B1FC main/func_8000B60C
    main/func_8000B780 main/func_8000BEB0 main/func_8000C02C main/func_8000C1A8 main/func_8000C674 main/func_80010800
    main/func_80011340 main/func_800119A4 main/func_80011A54 main/func_80011AC0 main/func_80011B68 main/func_80011BD8
    main/func_80012A8C main/func_80012B24 main/func_80013234 main/func_800135D0 main/func_800196F0 main/func_80019550
    main/func_8001A9A0 main/func_800266D0 main/func_800266E4 ovl4/func_800DC52C ovl4/func_800DC5A8
    ovl4/func_800E1540 ovl4/func_800E15E0 ovl4/func_800E161C ovl4/func_800E1658 ovl4/func_800E175C ovl4/func_8013CBAC
    ovl4/func_80130878
    ovl1/func_800DD6F4_ovl1 ovl1/func_800DD740_ovl1 ovl1/func_800DF938_ovl1 ovl1/func_800E0660_ovl1
    ovl1/func_800E7188_ovl1 ovl1/func_800E74B8_ovl1 ovl1/func_800E7558_ovl1 ovl1/func_800E75E0_ovl1
    ovl1/func_800E7644_ovl1 ovl1/func_800E83A0_ovl1 ovl2/func_8010CC10_ovl2
    main/func_8003D7C0 ovl5/func_801084CC_ovl5 ovl5/func_8011B2CC_ovl5 ovl5/func_8011B518_ovl5
    ovl5/func_8011B63C_ovl5 ovl5/func_8011B760_ovl5 ovl5/func_8011B87C_ovl5 ovl5/func_8011B998_ovl5
    ovl5/func_8011BB20_ovl5 ovl5/func_8011BE74_ovl5 ovl5/func_801272A4_ovl5 ovl5/func_801286E0_ovl5
    ovl5/func_80128750_ovl5 ovl5/func_80130C6C_ovl5)
list(TRANSFORM FM_RES_TEST_FILES REPLACE "(.+)" "${FM_DECOMP_DIR}/src/\\1.c")
add_library(res_convert_game OBJECT ${FM_RES_TEST_FILES})
fm_game_code(res_convert_game)
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    # Clang warns about each call of a function that was declared without its parameters, which the game's C has, and,
    # unlike GCC, about a string stored in a u8 pointer (func_8011BE74_ovl5.c); the match's files have both off too.
    fm_game_options(res_convert_game -Wno-unknown-warning-option -Wno-deprecated-non-prototype -Wno-pointer-sign)
endif()
add_library(res_convert_readers OBJECT ${CMAKE_CURRENT_LIST_DIR}/readers.c ${CMAKE_CURRENT_LIST_DIR}/boot_readers.c
            ${CMAKE_CURRENT_LIST_DIR}/editor_readers.c)
fm_game_code(res_convert_readers)
target_include_directories(res_convert_readers PRIVATE src)
target_compile_options(res_convert_readers PRIVATE ${FM_GAME_WARNINGS})

add_executable(res_convert ${CMAKE_CURRENT_LIST_DIR}/main.c ${CMAKE_CURRENT_LIST_DIR}/n64.c src/res_convert.c src/rom.c
    src/sha1.c src/game_heap.c $<TARGET_OBJECTS:res_convert_game> $<TARGET_OBJECTS:res_convert_readers>)
target_include_directories(res_convert PRIVATE src)
target_compile_definitions(res_convert PRIVATE FM_DECOMP_ROM="${FM_DECOMP_DIR}/baserom.z64")
fm_strict(res_convert)
if(NOT MSVC)
    target_link_libraries(res_convert PRIVATE m)
endif()
add_test(NAME res_convert COMMAND res_convert)
set_tests_properties(res_convert PROPERTIES SKIP_RETURN_CODE 77)
# Each planted mistake (main.c's --fault) must make the check that it names fail.
foreach(fault
        "none|FAIL: numbers after the conversion"
        "twice|FAIL: numbers after the conversion"
        "layout|FAIL: layouts"
        "backdrops|FAIL: menu backdrops"
        "halves|FAIL: moves"
        "names|FAIL: names"
        "palettes|FAIL: palettes"
        "pose|FAIL: animation poses"
        "sheets|FAIL: text sheets"
        "pictures|FAIL: menu pictures"
        "frames|FAIL: frame bank"
        "lists|FAIL: text banks and move lists"
        "editor|FAIL: editor tables")
    string(REPLACE "|" ";" fault "${fault}")
    list(GET fault 0 name)
    list(GET fault 1 message)
    add_test(NAME res_convert_fault_${name} COMMAND res_convert --fault ${name})
    set_tests_properties(res_convert_fault_${name} PROPERTIES SKIP_RETURN_CODE 77 PASS_REGULAR_EXPRESSION "${message}")
endforeach()
