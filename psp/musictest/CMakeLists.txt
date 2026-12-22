# XMB music test: a do-nothing EBOOT whose only purpose is its SND0.AT3 (the music the XMB plays when the game is highlighted in the list).
# Configure with -DTEST_TITLE=... -DTEST_SND0=<file> -DTEST_ICON=<png> -DTEST_NAME=<letter>
cmake_minimum_required(VERSION 3.11)
project(musictest C)
add_executable(${PROJECT_NAME} main.c)
target_compile_options(${PROJECT_NAME} PRIVATE -O2 -G0)
target_compile_definitions(${PROJECT_NAME} PRIVATE TEST_NAME="${TEST_NAME}")
target_link_libraries(${PROJECT_NAME} PRIVATE pspdebug pspdisplay pspge pspctrl)
create_pbp_file(TARGET ${PROJECT_NAME} ICON_PATH ${TEST_ICON} BACKGROUND_PATH NULL PREVIEW_PATH NULL MUSIC_PATH ${TEST_SND0} TITLE ${TEST_TITLE} VERSION 01.00)
