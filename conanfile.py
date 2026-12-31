#  AUI Framework - Declarative UI toolkit for modern C++20
#  Copyright (C) 2020-2025 Alex2772 and Contributors
#
#  SPDX-License-Identifier: MPL-2.0
#
#  This Source Code Form is subject to the terms of the Mozilla Public
#  License, v. 2.0. If a copy of the MPL was not distributed with this
#  file, You can obtain one at http://mozilla.org/MPL/2.0/.

import os
import re

from conan import ConanFile
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMakeToolchain, CMake, cmake_layout, CMakeDeps


class AUIRecipe(ConanFile):
    name = "aui"
    version = "8.0.0"

    # Optional metadata
    license = "MPL2"
    author = "Alex2772 <alex2772sc@gmail.com>"
    url = "https://github.com/aui-framework/aui"
    description = "Declarative UI toolkit for modern C++20"
    topics = ("ui")

    # Binary configuration
    settings = "os", "compiler", "build_type", "arch"
    options = {
        "shared": [True, False],
        "fPIC": [True, False],
        "ios_sign": [True, False]
    }
    default_options = {
        "shared": False,
        "fPIC": True,
        "fmt/*:header_only": True,
        "ios_sign": False,
    }

    implements = ["auto_shared_fpic"]

    # Sources are located in the same place as this recipe, copy them to the recipe
    exports_sources = "CMakeLists.txt", "aui.*", "cmake/*", "platform/*"
    # the regfx commit, see requirements()
    exports = "aui.views/cmake/regfx.cmake"

    @property
    def _min_cppstd(self):
        return "20"

    def layout(self):
        cmake_layout(self)

    def build_requirements(self):
        self.tool_requires("cmake/[>=3.16 <=4]")

    def requirements(self):
        # Common
        self.requires("zlib/1.3.1")
        self.requires("gtest/1.17.0")
        self.requires("benchmark/1.9.4")
        self.requires("simdutf/7.1.0")
        # Audio
        self.requires("opus/1.5.2")
        if self.settings.os == "Android":
            self.requires("oboe/1.8.0")
        # Core
        self.requires("fmt/11.2.0")
        self.requires("range-v3/0.12.0")
        if self.settings.os == "Linux":
            self.requires("libbacktrace/cci.20240730")
        # Crypt
        self.requires("mbedtls/3.6.4")
        # CURL
        self.requires("libcurl/8.15.0")
        # Image
        self.requires("libpng/1.6.59")
        self.requires("lunasvg/3.0.1")
        self.requires("libwebp/1.5.0")
        # Views
        self.requires("freetype/2.14.1")
        if self._regfx:
            # the recipes of regfx and its dependencies ConanCenter has no recipes of are in conan/: export them first
            # (conan export conan/<name>)
            self.requires(f"regfx/{self._regfx_version}")

    @property
    def _regfx(self):
        return str(self.settings.os) in {"Windows", "Linux", "Macos"}

    @property
    def _regfx_version(self):
        with open(os.path.join(self.recipe_folder, "aui.views", "cmake", "regfx.cmake")) as f:
            return re.search(r'set\(AUI_REGFX_VERSION "([0-9a-f]+)"', f.read()).group(1)

    def validate(self):
        if self.settings.get_safe("compiler.cppstd"):
            check_min_cppstd(self, 20)

    def generate(self):
        deps = CMakeDeps(self)
        deps.generate()
        tc = CMakeToolchain(self)
        tc.cache_variables["AUI_BUILD_EXAMPLES"] = False
        tc.cache_variables["AUI_INSTALL_RUNTIME_DEPENDENCIES"] = False
        tc.cache_variables["AUIB_NO_PRECOMPILED"] = True
        tc.cache_variables["AUIB_DISABLE"] = True
        tc.cache_variables["AUI_REGFX"] = self._regfx
        if self.settings.os == "iOS":
            tc.cache_variables["AUI_IOS_CODE_SIGNING_REQUIRED"] = self.options.ios_sign
        tc.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        cmake = CMake(self)
        cmake.install()

    def package_info(self):
        self.cpp_info.bindirs = [] # cspell:disable-line
        self.cpp_info.set_property("cmake_file_name", "aui")
        self.cpp_info.set_property("cmake_find_mode", "config")
        self.cpp_info.set_property("cmake_build_modules", ["aui-config.cmake"])
