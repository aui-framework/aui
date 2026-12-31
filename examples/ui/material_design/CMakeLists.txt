aui_executable(aui.example.material_design)
target_sources(aui.example.material_design PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/material/Ripple.cpp")
aui_link(aui.example.material_design PRIVATE aui::core aui::views)

if (CMAKE_BUILD_TYPE STREQUAL "Debug" AND (TARGET aui.dev_extras OR TARGET aui::dev_extras))
    aui_link(aui.example.material_design PRIVATE aui::dev_extras)
endif ()

if (TARGET aui.uitests)
    aui_enable_tests(aui.example.material_design)
endif ()

# Share the exact same embedded font files with the UI tests, including on the first build.
add_library(material_design_assets OBJECT)
target_link_libraries(material_design_assets PRIVATE aui::core)
target_compile_features(material_design_assets PRIVATE cxx_std_20)
aui_compile_assets(material_design_assets)
target_sources(aui.example.material_design PRIVATE $<TARGET_OBJECTS:material_design_assets>)
if (TARGET Tests AND TARGET aui.uitests)
    target_sources(Tests PRIVATE $<TARGET_OBJECTS:material_design_assets>)
endif ()

if (TARGET Benchmarks AND TARGET aui.uitests AND NOT (MSVC AND AUI_BUILD_FOR STREQUAL "winxp"))
    target_sources(Benchmarks PRIVATE benchmarks/RippleBenchmark.cpp material/Ripple.cpp)
endif ()
