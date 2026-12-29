aui_executable(aui.example.material_design)
aui_link(aui.example.material_design PRIVATE aui::core aui::views)
aui_compile_assets(aui.example.material_design)

if (CMAKE_BUILD_TYPE STREQUAL "Debug" AND (TARGET aui.dev_extras OR TARGET aui::dev_extras))
    aui_link(aui.example.material_design PRIVATE aui::dev_extras)
endif ()

if (TARGET aui.uitests)
    aui_enable_tests(aui.example.material_design)
endif ()
