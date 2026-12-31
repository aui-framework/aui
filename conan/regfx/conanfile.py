#  AUI Framework - Declarative UI toolkit for modern C++20
#  Copyright (C) 2020-2025 Alex2772 and Contributors
#
#  SPDX-License-Identifier: MPL-2.0
#
#  This Source Code Form is subject to the terms of the Mozilla Public
#  License, v. 2.0. If a copy of the MPL was not distributed with this
#  file, You can obtain one at http://mozilla.org/MPL/2.0/.

# regfx, the GPU renderer of AUI, at the commit aui.views/cmake/regfx.cmake pins: the version of the package is that
# commit. Desktop only: a shared library that hides its dependencies (FreeType, HarfBuzz, lunasvg...), so they are not
# visible to the application, which may have its own.
#
# The dependencies come from ConanCenter, except for those it has no recipe of (conan/lunasvg, conan/sheenbidi,
# conan/libunibreak). regfx imports them with aui.boot, which turns into find_package under AUIB_DISABLE.

import os
import re

from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy
from conan.tools.scm import Git


class RegfxRecipe(ConanFile):
    name = "regfx"
    license = "MPL-2.0"
    url = "https://github.com/aui-framework/regfx"
    description = "GPU renderer of AUI: D3D12, Vulkan, Metal, OpenGL"
    package_type = "shared-library"
    settings = "os", "compiler", "build_type", "arch"
    default_options = {
        "harfbuzz/*:with_freetype": True,
        "harfbuzz/*:with_glib": False,
        "harfbuzz/*:with_icu": False,
        "harfbuzz/*:with_gdi": False,
        "harfbuzz/*:with_uniscribe": False,
        "harfbuzz/*:with_directwrite": False,
        "harfbuzz/*:with_subset": False,
        "freetype/*:subpixel": True,
    }

    def set_version(self):
        pin = os.path.join(self.recipe_folder, "..", "..", "aui.views", "cmake", "regfx.cmake")
        with open(pin) as f:
            self.version = re.search(r'set\(AUI_REGFX_VERSION "([0-9a-f]+)"', f.read()).group(1)

    @property
    def _vulkan(self):
        return self.settings.os in ["Windows", "Linux"]

    def validate(self):
        if self.settings.os not in ["Windows", "Linux", "Macos"]:
            raise ConanInvalidConfiguration("regfx is packaged for desktop only")

    def requirements(self):
        # linked into the shared library and hidden there
        private = dict(visible=False)
        # HarfBuzz asks for an older one
        self.requires("freetype/2.14.1", force=True, **private)
        self.requires("harfbuzz/10.4.0", **private)
        self.requires("lunasvg/3.5.0-regfx", **private)
        self.requires("sheenbidi/3.0.0", **private)
        self.requires("libunibreak/8.0", **private)
        if self._vulkan:
            # regfx/backend_vulkan.hpp includes vulkan/vulkan.h
            self.requires("vulkan-headers/1.4.313.0", transitive_headers=True)

    def layout(self):
        cmake_layout(self, src_folder="src")

    def source(self):
        git = Git(self)
        git.clone(self.url, target=".")
        git.checkout(str(self.version))

    def generate(self):
        CMakeDeps(self).generate()
        tc = CMakeToolchain(self)
        tc.cache_variables["AUIB_DISABLE"] = True
        tc.cache_variables["BUILD_SHARED_LIBS"] = True
        tc.cache_variables["REGFX_INSTALL"] = True
        tc.cache_variables["REGFX_GPU_OPENGL"] = True
        tc.cache_variables["REGFX_GPU_D3D12"] = self.settings.os == "Windows"
        tc.cache_variables["REGFX_GPU_VULKAN"] = bool(self._vulkan)
        tc.cache_variables["REGFX_GPU_METAL"] = self.settings.os == "Macos"
        for option in ["REGFX_VIDEO", "REGFX_EXAMPLES", "REGFX_TESTS", "REGFX_COMPILER", "REGFX_IMGUI"]:
            tc.cache_variables[option] = False
        # regfx links the `freetype` target of its own FreeType package
        tc.cache_variables["CMAKE_PROJECT_TOP_LEVEL_INCLUDES"] = os.path.join(self.generators_folder, "regfx-conan.cmake")
        tc.generate()
        with open(os.path.join(self.generators_folder, "regfx-conan.cmake"), "w") as f:
            f.write("find_package(freetype REQUIRED)\n"
                    "if (NOT TARGET freetype)\n"
                    "    add_library(freetype INTERFACE IMPORTED)\n"
                    "    target_link_libraries(freetype INTERFACE Freetype::Freetype)\n"
                    "endif ()\n")

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        copy(self, "LICENSE", self.source_folder, os.path.join(self.package_folder, "licenses"))
        CMake(self).install()

    def package_info(self):
        # regfx's own package config: it sets regfx_SHADER_DIR, where the precompiled shaders are
        self.cpp_info.set_property("cmake_find_mode", "none")
        self.cpp_info.builddirs = [os.path.join("lib", "cmake", "regfx")]
        self.cpp_info.libs = ["regfx"]
        self.cpp_info.defines = ["REGFX_DYNAMIC_IMPORT"]
