aui_executable(aui.example.design_system)
aui_link(aui.example.design_system PRIVATE aui::core aui::views)

if (TARGET aui.uitests)
    aui_enable_tests(aui.example.design_system)
endif()
