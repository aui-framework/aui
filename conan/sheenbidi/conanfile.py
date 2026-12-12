#  AUI Framework - Declarative UI toolkit for modern C++20
#  Copyright (C) 2020-2025 Alex2772 and Contributors
#
#  SPDX-License-Identifier: MPL-2.0
#
#  This Source Code Form is subject to the terms of the Mozilla Public
#  License, v. 2.0. If a copy of the MPL was not distributed with this
#  file, You can obtain one at http://mozilla.org/MPL/2.0/.

# SheenBidi (Unicode bidirectional algorithm), a dependency of regfx. ConanCenter has no recipe of it.

import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy
from conan.tools.scm import Git


class SheenBidiRecipe(ConanFile):
    name = "sheenbidi"
    version = "3.0.0"
    license = "Apache-2.0"
    url = "https://github.com/Tehreer/SheenBidi"
    description = "Unicode bidirectional algorithm"
    settings = "os", "compiler", "build_type", "arch"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}
    implements = ["auto_shared_fpic"]

    def configure(self):
        self.settings.rm_safe("compiler.libcxx")
        self.settings.rm_safe("compiler.cppstd")

    def layout(self):
        cmake_layout(self, src_folder="src")

    def source(self):
        git = Git(self)
        git.clone(self.url, target=".")
        git.checkout(f"v{self.version}")

    def generate(self):
        tc = CMakeToolchain(self)
        tc.cache_variables["SB_CONFIG_UNITY"] = True
        tc.cache_variables["BUILD_TESTING"] = False
        tc.cache_variables["BUILD_GENERATOR"] = False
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
        self.cpp_info.set_property("cmake_file_name", "SheenBidi")
        self.cpp_info.set_property("cmake_target_name", "SheenBidi::SheenBidi")
        self.cpp_info.libs = ["SheenBidi"]
