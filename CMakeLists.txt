cmake_minimum_required(VERSION 3.20)
project(BugTooPort C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/W4 /WX /utf-8)
else()
    add_compile_options(-Wall -Wextra -Werror)
endif()

add_library(btcore STATIC
    src/core/sha256.c
    src/core/cdimage.c
    src/core/identity.c
    src/core/bff.c
    src/core/prgb.c
    src/core/back_vdp2.c
    src/core/bmap.c
    src/core/model_3dd.c
    src/core/aiai.c
    src/core/sprite_gra.c
    src/core/sndd_pcm.c
    src/core/duck_avi.c
    src/core/level_catalog.c
    src/core/save_bup.c
    src/core/saturn_pad.c
    src/core/bt_font.c
    src/core/upscale.c
    src/core/game_state.c
    src/platform/config.c
    src/platform/host_input.c
    src/platform/host_audio.c
)
target_include_directories(btcore PUBLIC src)
if (WIN32)
    target_link_libraries(btcore PUBLIC user32 gdi32 winmm)
else()
    target_link_libraries(btcore PUBLIC m)
endif()

if (WIN32)
    add_executable(bugtoo src/tools/bugtoo.c src/platform/bugtoo.rc)
else()
    add_executable(bugtoo src/tools/bugtoo.c)
endif()
target_link_libraries(bugtoo PRIVATE btcore)

add_executable(btverify src/tools/btverify.c)
target_link_libraries(btverify PRIVATE btcore)

enable_testing()

set(BT_DEFAULT_DISC "${CMAKE_SOURCE_DIR}/Bug Too! (USA).cue")
set(BT_DEFAULT_MANIFEST "${CMAKE_SOURCE_DIR}/manifest/versions.txt")

foreach(t
    test_sha256
    test_cdimage
    test_bff
    test_prgb_back
    test_bmap_sprite
    test_duck_avi
    test_level_catalog
    test_save_config
    test_upscale
    test_host_input
    test_audio_mixer
    test_3dd_aiai
    test_game_state
    test_ui_screens
)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE btcore)
    add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
    set_tests_properties(${t} PROPERTIES
        ENVIRONMENT "BT_DISC=${BT_DEFAULT_DISC};BT_MANIFEST=${BT_DEFAULT_MANIFEST}"
    )
endforeach()

add_test(NAME test_cli_verify_quick
    COMMAND btverify --disc "${BT_DEFAULT_DISC}" --manifest "${BT_DEFAULT_MANIFEST}" --quick --scan-assets)

add_test(NAME test_cli_bugtoo_check
    COMMAND bugtoo "${BT_DEFAULT_DISC}" "${BT_DEFAULT_MANIFEST}" --check --autoplay --mute --save-dir "${CMAKE_BINARY_DIR}/check_save")
