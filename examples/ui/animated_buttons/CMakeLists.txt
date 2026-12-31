cmake_minimum_required(VERSION 3.10)

aui_executable(aui.example.animated_buttons)
aui_link(aui.example.animated_buttons PRIVATE aui::core aui::views)
if (CMAKE_BUILD_TYPE STREQUAL "Debug" AND (TARGET aui.dev_extras OR TARGET aui::dev_extras))
    aui_link(aui.example.animated_buttons PRIVATE aui::dev_extras)
endif ()
target_sources(aui.example.animated_buttons PRIVATE ../material_design/material/Ripple.cpp)
