aui_executable(aui.example.design_system)
aui_link(aui.example.design_system PRIVATE aui::core aui::views)
aui_compile_assets(aui.example.design_system)

if (TARGET aui.uitests)
    aui_enable_tests(aui.example.design_system)
endif()
target_sources(aui.example.design_system PRIVATE ../material_design/material/Ripple.cpp)
