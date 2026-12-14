cmake_minimum_required(VERSION 3.10)

if(AUIB_DISABLE)
    find_package(PNG REQUIRED)
else()
    auib_import(PNG https://github.com/pnggroup/libpng
                VERSION v1.6.59
                CMAKE_ARGS
                  -DPNG_SHARED=OFF
                  -DPNG_STATIC=ON
                  -DPNG_FRAMEWORK=OFF
                  -DPNG_TESTS=OFF
                  -DPNG_TOOLS=OFF
    )
endif()

if(AUIB_DISABLE)
    find_package(lunasvg REQUIRED CONFIG)
elseif(NOT BUILD_SHARED_LIBS OR AUI_PLATFORM_EMSCRIPTEN OR AUI_PLATFORM_IOS OR AUI_PLATFORM_ANDROID)
    # static builds (always on these platforms) link regfx statically, and so is regfx there: a single lunasvg, the one regfx needs (its version
    # and patch, see cmake/dependencies.cmake of regfx)
    auib_import(lunasvg https://github.com/sammycage/lunasvg
                VERSION efcc2a130dc079fe57ce21edcb557c88830f8228
                LINK STATIC
                PATCHES cmake/lunasvg.patch
                # svg2png would need a signing team on iOS
                CMAKE_ARGS -DLUNASVG_DISABLE_LOAD_SYSTEM_FONTS=ON -DLUNASVG_BUILD_EXAMPLES=OFF
                           -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
else()
    auib_import(lunasvg https://github.com/sammycage/lunasvg
                VERSION v3.3.0
                CMAKE_ARGS -DLUNASVG_BUILD_EXAMPLES=OFF -DPLUTOVG_BUILD_EXAMPLES=OFF
    )
endif()

set(WEBP_COMPONENTS_TO_DISABLE ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO LIBWEBPMUX WEBPMUX EXTRAS)

foreach(_component ${WEBP_COMPONENTS_TO_DISABLE})
    list(APPEND WEBP_CMAKE_ARGS "-DWEBP_BUILD_${_component}=OFF")
endforeach()

if(AUIB_DISABLE)
    find_package(WebP REQUIRED CONFIG)
else()
    auib_import(WebP https://github.com/webmproject/libwebp VERSION v1.6.0 CMAKE_ARGS ${WEBP_CMAKE_ARGS})
endif()

aui_module(aui.image WHOLEARCHIVE EXPORT aui)

if(NOT MSVC OR (MSVC_VERSION GREATER_EQUAL 1900))
    include(CheckSymbolExists)
    check_symbol_exists(snprintf "stdio.h" HAVE_SNPRINTF)
    if(HAVE_SNPRINTF)
        target_compile_definitions(aui.image PUBLIC HAVE_SNPRINTF=1)
    endif()
endif()

add_subdirectory(3rdparty)

aui_link(aui.image PRIVATE aui::core PNG::PNG lunasvg::lunasvg WebP::webp WebP::webpdemux)

aui_enable_tests(aui.image)
