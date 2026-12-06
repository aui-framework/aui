# Replay of a gntrace (a frame captured by AUI):
#
#   cmake -B build && cmake --build build && build/replay
#
# draws the frame of trace.h, compares it with debugee-reference.png and with draws/*.png (if captured) and names the
# first draw that differs.

cmake_minimum_required(VERSION 3.16)
project(gntrace_replay C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# AUI.Boot, the package manager of AUI, brings SDL3
if (NOT EXISTS ${CMAKE_BINARY_DIR}/aui.boot.cmake)
    file(DOWNLOAD https://raw.githubusercontent.com/aui-framework/aui/master/aui.boot.cmake
         ${CMAKE_BINARY_DIR}/aui.boot.cmake)
endif ()
include(${CMAKE_BINARY_DIR}/aui.boot.cmake)
set(AUIB_SDL3_VALIDATE OFF)
auib_import(SDL3 https://github.com/libsdl-org/SDL VERSION release-3.2.26)

include(FetchContent)
FetchContent_Declare(stb
        GIT_REPOSITORY https://github.com/nothings/stb
        GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799)
FetchContent_MakeAvailable(stb)

add_executable(replay main.cpp)
target_include_directories(replay PRIVATE ${stb_SOURCE_DIR})
target_compile_definitions(replay PRIVATE GNTRACE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
if (TARGET SDL3::SDL3-static)
    target_link_libraries(replay PRIVATE SDL3::SDL3-static)
else ()
    target_link_libraries(replay PRIVATE SDL3::SDL3)
endif ()
