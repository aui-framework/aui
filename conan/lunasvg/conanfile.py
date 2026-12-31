#  AUI Framework - Declarative UI toolkit for modern C++20
#  Copyright (C) 2020-2025 Alex2772 and Contributors
#
#  SPDX-License-Identifier: MPL-2.0
#
#  This Source Code Form is subject to the terms of the Mozilla Public
#  License, v. 2.0. If a copy of the MPL was not distributed with this
#  file, You can obtain one at http://mozilla.org/MPL/2.0/.

# lunasvg with the patch of regfx (Document::record): the one regfx is built with. ConanCenter has no such version.

import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy
from conan.tools.scm import Git

COMMIT = "efcc2a130dc079fe57ce21edcb557c88830f8228"


class LunasvgRecipe(ConanFile):
    name = "lunasvg"
    version = "3.5.0-regfx"
    license = "MIT"
    url = "https://github.com/sammycage/lunasvg"
    description = "SVG rendering library, patched for regfx"
    settings = "os", "compiler", "build_type", "arch"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}
    implements = ["auto_shared_fpic"]

    def export_sources(self):
        copy(self, "lunasvg.patch", os.path.join(self.recipe_folder, "..", "..", "aui.image", "cmake"),
             self.export_sources_folder)

    def layout(self):
        cmake_layout(self, src_folder="src")

    def source(self):
        git = Git(self)
        git.clone(self.url, target=".")
        git.checkout(COMMIT)
        git.run("submodule update --init --recursive")
        git.run(f"apply \"{os.path.join(self.export_sources_folder, 'lunasvg.patch')}\"")

    def generate(self):
        tc = CMakeToolchain(self)
        tc.cache_variables["LUNASVG_DISABLE_LOAD_SYSTEM_FONTS"] = True
        tc.cache_variables["LUNASVG_BUILD_EXAMPLES"] = False
        tc.cache_variables["PLUTOVG_BUILD_EXAMPLES"] = False
        tc.cache_variables["CMAKE_POLICY_VERSION_MINIMUM"] = "3.5"
        tc.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        copy(self, "LICENSE", self.source_folder, os.path.join(self.package_folder, "licenses"))
        CMake(self).install()

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "lunasvg")
        self.cpp_info.set_property("cmake_target_name", "lunasvg::lunasvg")
        self.cpp_info.includedirs = ["include/lunasvg"]
        self.cpp_info.libs = ["lunasvg"] if self.options.shared else ["lunasvg", "plutovg"]
        if not self.options.shared:
            self.cpp_info.defines = ["LUNASVG_BUILD_STATIC"]
        if self.settings.os in ["Linux", "FreeBSD"]:
            self.cpp_info.system_libs = ["m"]
