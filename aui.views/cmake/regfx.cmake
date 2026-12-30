# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

# The optional regfx renderer (https://github.com/aui-framework/regfx): D3D12, Vulkan, Metal, OpenGL and OpenGL ES.
#
# aui_module globs every source, so the files of the renderer (a directory or a file named Regfx*) are dropped from the
# target unless AUI_REGFX is on.

option(AUI_REGFX "Build the regfx renderer (Vulkan, D3D12, Metal, OpenGL, OpenGL ES)" ON)
set(AUI_REGFX_URL "https://github.com/aui-framework/regfx" CACHE STRING
    "Where to get regfx from: a git URL, or a path to a local checkout (e.g. ../aui-regfx)")
# The pin is not a cache variable: a cache entry keeps the value it got on the first configure, so an updated pin would
# never reach an existing build directory (a stale "master" kept failing every configure with a missing remote ref).
# The pin is AUI's decision; AUI_REGFX_VERSION_OVERRIDE is the way to deviate from it.
set(AUI_REGFX_VERSION_OVERRIDE "" CACHE STRING "Overrides the revision of regfx pinned by AUI: a tag, a branch or a commit")
set(_aui_regfx_version "3a101641371a3507bc5d173d88d87757d2736270")
if (DEFINED AUI_REGFX_VERSION AND NOT (AUI_REGFX_VERSION STREQUAL "${_aui_regfx_version}")
        AND NOT AUI_REGFX_VERSION_OVERRIDE)
    message(WARNING "AUI_REGFX_VERSION=${AUI_REGFX_VERSION} is ignored, the pinned revision ${_aui_regfx_version} is used "
            "instead. Set AUI_REGFX_VERSION_OVERRIDE to use another revision, or drop the stale entry with "
            "cmake -U AUI_REGFX_VERSION <build dir>")
endif ()
set(AUI_REGFX_VERSION "${_aui_regfx_version}")
if (AUI_REGFX_VERSION_OVERRIDE)
    set(AUI_REGFX_VERSION "${AUI_REGFX_VERSION_OVERRIDE}")
endif ()
unset(_aui_regfx_version)

if (NOT AUI_REGFX)
    get_target_property(_aui_views_srcs aui.views SOURCES)
    list(FILTER _aui_views_srcs EXCLUDE REGEX "/Regfx[^/]*$|/Regfx/")
    set_property(TARGET aui.views PROPERTY SOURCES ${_aui_views_srcs})
    return()
endif ()

# regfx brings its own FreeType, HarfBuzz, etc. On desktop it is built as a shared library with hidden symbols (see
# its README), so none of them clashes with AUI's.
set(_regfx_gpu_args -DREGFX_GPU_OPENGL=ON)
if (AUI_PLATFORM_WIN)
    list(APPEND _regfx_gpu_args -DREGFX_GPU_D3D12=ON -DREGFX_GPU_VULKAN=ON -DREGFX_GPU_METAL=OFF)
elseif (AUI_PLATFORM_MACOS)
    list(APPEND _regfx_gpu_args -DREGFX_GPU_D3D12=OFF -DREGFX_GPU_VULKAN=OFF -DREGFX_GPU_METAL=ON)
elseif (AUI_PLATFORM_ANDROID OR AUI_PLATFORM_IOS OR AUI_PLATFORM_EMSCRIPTEN)
    list(APPEND _regfx_gpu_args -DREGFX_GPU_D3D12=OFF -DREGFX_GPU_VULKAN=OFF -DREGFX_GPU_METAL=OFF)
else ()
    list(APPEND _regfx_gpu_args -DREGFX_GPU_D3D12=OFF -DREGFX_GPU_VULKAN=ON -DREGFX_GPU_METAL=OFF)
endif ()

# the Vulkan glue includes vulkan/vulkan.h unconditionally: drop it where regfx has no Vulkan backend
if (NOT "-DREGFX_GPU_VULKAN=ON" IN_LIST _regfx_gpu_args)
    get_target_property(_aui_views_srcs aui.views SOURCES)
    list(FILTER _aui_views_srcs EXCLUDE REGEX "/Regfx/RegfxVulkan[^/]*$")
    set_property(TARGET aui.views PROPERTY SOURCES ${_aui_views_srcs})
endif ()

# relative to the root of AUI
if (NOT IS_ABSOLUTE "${AUI_REGFX_URL}" AND EXISTS "${CMAKE_SOURCE_DIR}/${AUI_REGFX_URL}")
    set(AUI_REGFX_URL "${CMAKE_SOURCE_DIR}/${AUI_REGFX_URL}")
endif ()

# the Vulkan headers regfx's package config asks for (backend_vulkan.hpp includes vulkan/vulkan.h)
if ("-DREGFX_GPU_VULKAN=ON" IN_LIST _regfx_gpu_args)
    auib_import(VulkanHeaders https://github.com/KhronosGroup/Vulkan-Headers
            VERSION v1.4.315
            CMAKE_ARGS -DVULKAN_HEADERS_ENABLE_TESTS=OFF -DVULKAN_HEADERS_ENABLE_MODULE=OFF
                       -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
endif ()

# static builds (always on web pages, Android and iOS) get a static regfx (see aui.image for lunasvg)
# regfx is built against AUI's copies of the packages both import. A shared regfx hides its own FreeType and lunasvg
# (they are PRIVATE there), a static one is linked with AUI's.
set(_regfx_link SHARED)
set(_regfx_override ZLIB PNG)
if ("-DREGFX_GPU_VULKAN=ON" IN_LIST _regfx_gpu_args)
    list(APPEND _regfx_override VulkanHeaders)
endif ()
if (NOT BUILD_SHARED_LIBS OR AUI_PLATFORM_EMSCRIPTEN OR AUI_PLATFORM_IOS OR AUI_PLATFORM_ANDROID)
    set(_regfx_link STATIC)
    list(APPEND _regfx_override Freetype lunasvg)
    # a static regfx finds its dependencies from the application: FreeType is AUI's one
    find_package(freetype CONFIG REQUIRED PATHS "${Freetype_DIR}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    # an application that takes AUI as an installed package resolves the dependencies by the commands recorded for the
    # config of AUI, which import FreeType as `Freetype`; the config of regfx (and of HarfBuzz) asks for `freetype`
    set_property(GLOBAL APPEND_STRING PROPERTY AUI_BOOT_DEPS
            "find_package(freetype CONFIG REQUIRED PATHS \"\${Freetype_DIR}\" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)\n")
    set(AUIB_REGFX_VALIDATE OFF)
endif ()

auib_import(regfx ${AUI_REGFX_URL}
        VERSION ${AUI_REGFX_VERSION}
        LINK ${_regfx_link}
        OVERRIDE ${_regfx_override}
        CMAKE_ARGS
            ${_regfx_gpu_args}
            -DREGFX_VIDEO=OFF
            -DREGFX_EXAMPLES=OFF
            -DREGFX_TESTS=OFF
            -DREGFX_COMPILER=OFF)

if (NOT TARGET regfx::regfx)
    message(FATAL_ERROR "AUI_REGFX: regfx::regfx was not imported")
endif ()

aui_link(aui.views PRIVATE regfx::regfx)
if (AUI_PLATFORM_WIN)
    # RegfxD3D12 makes the device and the swap chain itself; regfx links these privately
    target_link_libraries(aui.views PRIVATE d3d12 dxgi)
endif ()
if (AUI_PLATFORM_MACOS)
    # RegfxMetalMacOS (metal-cpp)
    target_link_libraries(aui.views PUBLIC "-framework Metal")
endif ()
target_compile_definitions(aui.views PRIVATE AUI_REGFX=1)

# Backends compiled into regfx (the same set as above), for the renderer's own #if.
foreach (_def REGFX_GPU_OPENGL REGFX_GPU_VULKAN REGFX_GPU_D3D12 REGFX_GPU_METAL)
    if ("-D${_def}=ON" IN_LIST _regfx_gpu_args)
        target_compile_definitions(aui.views PRIVATE ${_def}=1)
    endif ()
endforeach ()
# regfx/backend_gl.hpp includes this instead of its own glad, which would clash with AUI's
target_compile_definitions(aui.views PRIVATE "REGFX_GL_HEADER=<AUI/GL/gl.h>")

# The precompiled shaders (*.rgsh) go into the binary: regfx asks for "<backend>/NAME.rgsh", AUI serves them as
# the assets ":regfx/<backend>/NAME.rgsh".
# set by regfx's package config on its target (a variable would stay in the scope of auib_import under AUIB_DISABLE)
get_target_property(_regfx_shader_dir regfx::regfx REGFX_SHADER_DIR)
set(_regfx_shader_backends gl gles)
if (AUI_PLATFORM_WIN)
    list(APPEND _regfx_shader_backends d3d12 vulkan)
elseif (AUI_PLATFORM_MACOS)
    list(APPEND _regfx_shader_backends metal)
elseif (NOT AUI_PLATFORM_ANDROID AND NOT AUI_PLATFORM_IOS AND NOT AUI_PLATFORM_EMSCRIPTEN)
    list(APPEND _regfx_shader_backends vulkan)
endif ()
foreach (_backend ${_regfx_shader_backends})
    file(GLOB _rgsh "${_regfx_shader_dir}/${_backend}/*.rgsh")
    if (NOT _rgsh)
        message(WARNING "AUI_REGFX: no ${_backend} shaders in ${_regfx_shader_dir}/${_backend}")
    endif ()
    foreach (_file ${_rgsh})
        get_filename_component(_name "${_file}" NAME)
        aui_compile_assets_add(aui.views "${_file}" "regfx/${_backend}/${_name}")
    endforeach ()
endforeach ()
