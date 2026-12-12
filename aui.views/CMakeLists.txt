cmake_minimum_required(VERSION 3.10)

option(AUI_SHOW_TOUCHES "Show debug touches" OFF)

cmake_policy(SET CMP0072 NEW)

auib_use_system_libs_begin()
find_package(OpenGL)
auib_use_system_libs_end()

if (OPENGL_FOUND OR ANDROID OR IOS)
    if (AUI_PLATFORM_LINUX)
        # fontconfig, cairo and GTK load the system FreeType into the process. A bundled FreeType would export the same
        # FT_* symbols and take over their calls, so GTK would draw text with a FreeType built without PNG support.
        # pkg-config is used because FindFreetype honours a Freetype_ROOT left in the cache by an earlier import of the
        # bundled FreeType.
        auib_use_system_libs_begin()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(FREETYPE2 REQUIRED IMPORTED_TARGET freetype2)
        auib_use_system_libs_end()
        set(_aui_freetype PkgConfig::FREETYPE2)
    elseif(AUIB_DISABLE)
        find_package(freetype REQUIRED CONFIG)
        set(_aui_freetype freetype)
    else()
        # Freetype 2.14.1 fails to build with recent CMake versions due to policy issues.
        # Setting CMAKE_POLICY_VERSION_MINIMUM to 3.5 is a workaround.
        # See also: https://github.com/aui-framework/aui/pull/687
        auib_import(Freetype https://github.com/freetype/freetype
                    VERSION VER-2-14-1
                    CONFIG_ONLY
                    CMAKE_ARGS
                      -DFT_DISABLE_BZIP2=ON
                      -DFT_DISABLE_PNG=ON
                      -DFT_DISABLE_HARFBUZZ=ON
                      -DFT_DISABLE_BROTLI=ON
                      -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        )
        set(_aui_freetype freetype)
    endif()

    if (NOT TARGET ${_aui_freetype})
        message(FATAL_ERROR "Freetype not imported")
    endif ()


    aui_module(aui.views EXPORT aui)
    aui_enable_tests(aui.views)

    if (AUI_PLATFORM_LINUX)
        auib_use_system_libs_begin()
        find_package(PkgConfig REQUIRED)

        # libdbus is dual-licensed (AFL-2.1 OR GPL-2.0-or-later). AUI uses it under AFL-2.1 only; do not link it
        # statically or bundle it in a way that would require the GPL option.
        pkg_check_modules(DBUS REQUIRED IMPORTED_TARGET dbus-1)
        pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
        pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)

        auib_use_system_libs_end()

        aui_link(aui.views PRIVATE
                X11::X11 X11::Xrandr X11::Xcursor X11::Xi
                Fontconfig::Fontconfig
                PkgConfig::DBUS
                PkgConfig::GLIB
                PkgConfig::GIO
        )
        if (TARGET Tests)
            # ADBusTest uses libdbus API directly to build messages. Tests target is declared in another directory,
            # hence properties instead of target_link_libraries.
            set_property(TARGET Tests APPEND PROPERTY INCLUDE_DIRECTORIES ${DBUS_INCLUDE_DIRS})
            set_property(TARGET Tests APPEND PROPERTY LINK_LIBRARIES ${DBUS_LINK_LIBRARIES})
        endif ()

        file(GLOB_RECURSE sigs src/ *.sigs)
        _aui_check_toolbox()
        foreach (sig ${sigs})
            get_filename_component(_out ${sig} NAME)
            set(_out "${CMAKE_CURRENT_BINARY_DIR}/${_out}.cpp")
            add_custom_command(
                    DEPENDS ${sig}
                    OUTPUT ${_out}
                    COMMAND ${AUI_TOOLBOX_EXE}
                    ARGS generate_dl_stubs ${sig} ${_out}
            )
            target_sources(aui.views PRIVATE ${_out})
        endforeach ()
    endif ()

    if (NOT AUI_PLATFORM_WIN)
        aui_compile_assets(aui.views)
    else ()
        aui_compile_assets(aui.views EXCLUDE uni/font/Roboto.ttf)
    endif ()

    auisl_shader(aui.views basic.vsh)
    auisl_shader(aui.views basic_uv.vsh)
    auisl_shader(aui.views shadow.fsh)
    auisl_shader(aui.views shadow_inner.fsh)
    auisl_shader(aui.views rect_solid.fsh)
    auisl_shader(aui.views rect_solid_rounded.fsh)
    auisl_shader(aui.views rect_textured.fsh)
    auisl_shader(aui.views rect_unblend.fsh)
    auisl_shader(aui.views rect_gradient.fsh)
    auisl_shader(aui.views rect_gradient_rounded.fsh)
    auisl_shader(aui.views border_rounded.fsh)
    auisl_shader(aui.views symbol.vsh)
    auisl_shader(aui.views symbol.fsh)
    auisl_shader(aui.views symbol_sub.fsh)
    auisl_shader(aui.views square_sector.fsh)
    auisl_shader(aui.views line_solid_dashed.fsh)

    target_compile_definitions(aui.views PRIVATE
        $<$<OR:$<PLATFORM_ID:MinGW>,$<PLATFORM_ID:Windows>>:UNICODE=1>
        $<$<CXX_COMPILER_ID:AppleClang>:GL_SILENCE_DEPRECATION=1>
    )
    if (AUI_SHOW_TOUCHES)
        target_compile_definitions(aui.views PUBLIC AUI_SHOW_TOUCHES=1)
    endif ()
    # glad's function pointers are visible outside of the library: the frame capture of aui.dev_extras swaps them
    set(_aui_views_shared $<STREQUAL:$<TARGET_PROPERTY:aui.views,TYPE>,SHARED_LIBRARY>)
    target_compile_definitions(aui.views PUBLIC $<${_aui_views_shared}:GLAD_GLAPI_EXPORT=1>
                                         PRIVATE $<${_aui_views_shared}:GLAD_GLAPI_EXPORT_BUILD=1>)


    aui_link(aui.views PUBLIC aui::core aui::image)
    aui_link(aui.views PRIVATE aui::xml)

    if(${CMAKE_VERSION} VERSION_GREATER_EQUAL "3.19.0" AND TARGET freetype)
        set_target_properties(freetype PROPERTIES INSTALL_NAME_DIR "@rpath" BUILD_WITH_INSTALL_RPATH 1)
    endif ()
    if (AUI_PLATFORM_ANDROID)
        aui_link(aui.views PRIVATE EGL GLESv2 GLESv3)
        aui_link(aui.views PRIVATE freetype)
    elseif (AUI_PLATFORM_IOS)
        auib_use_system_libs_begin()
        find_library(OPENGL OpenGLES REQUIRED)
        find_library(CORETEXT CoreText REQUIRED)
        find_library(COREFOUNDATION CoreFoundation REQUIRED)
        auib_use_system_libs_end()
        aui_link(aui.views PRIVATE ${OPENGL} ${CORETEXT} ${COREFOUNDATION})
        aui_link(aui.views PUBLIC freetype)
    elseif (AUI_PLATFORM_EMSCRIPTEN)
        aui_link(aui.views PUBLIC freetype)
        # WebGL 2 when available (see OpenGLRenderingContextImpl.cpp), WebGL 1 otherwise
        target_link_options(aui.views PUBLIC -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=1 -sGL_ENABLE_GET_PROC_ADDRESS=1)
    else ()
        aui_link(aui.views PRIVATE ${_aui_freetype})
        aui_link(aui.views PRIVATE OpenGL::GL)

        if (AUI_PLATFORM_LINUX)
            auib_use_system_libs_begin()
            find_package(X11 REQUIRED)
            find_package(Fontconfig REQUIRED)
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(epoxy REQUIRED IMPORTED_TARGET epoxy)
            auib_use_system_libs_end()
            aui_link(aui.views PRIVATE PkgConfig::epoxy)
        endif ()

        if (WIN32)
            aui_link(aui.views PRIVATE dwmapi)
            aui_link(aui.views PRIVATE winmm)
            aui_link(aui.views PRIVATE shlwapi shell32 ole32)
            if (MINGW)
                find_package(ZLIB REQUIRED)
                aui_link(aui.views PRIVATE ZLIB::ZLIB)
            endif ()
        elseif (AUI_PLATFORM_MACOS)
            aui_link(aui.views PRIVATE OpenGL::GL)
            target_link_libraries(aui.views PUBLIC "-framework AppKit"
                    "-framework Cocoa"
                    "-framework CoreData"
                    "-framework Foundation"
                    "-framework QuartzCore")
            if(CMAKE_SYSTEM_VERSION VERSION_GREATER_EQUAL "20.0")
                target_link_libraries(aui.views PUBLIC "-framework UniformTypeIdentifiers")
            endif()
        endif ()
    endif ()
else ()
    message("OpenGL library was not found. Disabling aui.views")
endif ()