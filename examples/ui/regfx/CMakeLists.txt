cmake_minimum_required(VERSION 3.10)

aui_executable(aui.example.regfx)
aui_compile_assets(aui.example.regfx)
aui_link(aui.example.regfx PRIVATE aui::core aui::views)

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    aui_link(aui.example.regfx PRIVATE aui::dev_extras)
endif ()
