cmake_minimum_required(VERSION 3.10)

aui_module(aui.dev_extras EXPORT aui WHOLEARCHIVE)
aui_enable_tests(aui.dev_extras)

aui_link(aui.dev_extras PUBLIC aui::core aui::json)

# remote agent
aui_link(aui.dev_extras PRIVATE aui::views aui::curl)

# the mouse pointer of the remote control overlay
aui_compile_assets(aui.dev_extras)

# tests/ELFObjectLoaderTest.cpp links version 2 of tests/ELFObjectLoaderTest_target.cpp into the running tests: the same
# file built once more as an object file. Position independent, as libraries are: GOT and TLS descriptor relocations.
if (TARGET Tests AND AUI_PLATFORM_LINUX AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    add_library(aui.dev_extras.elf_loader_patch OBJECT tests/ELFObjectLoaderTest_target.cpp)
    target_compile_definitions(aui.dev_extras.elf_loader_patch PRIVATE AUI_ELF_LOADER_PATCH=1)
    set_target_properties(aui.dev_extras.elf_loader_patch PROPERTIES POSITION_INDEPENDENT_CODE ON)
    add_dependencies(Tests aui.dev_extras.elf_loader_patch)
    set_source_files_properties(tests/ELFObjectLoaderTest.cpp TARGET_DIRECTORY Tests PROPERTIES COMPILE_DEFINITIONS
                                "AUI_ELF_LOADER_PATCH_OBJECT=\"$<TARGET_OBJECTS:aui.dev_extras.elf_loader_patch>\"")
endif ()
