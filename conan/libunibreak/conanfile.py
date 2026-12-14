#  AUI Framework - Declarative UI toolkit for modern C++20
#  Copyright (C) 2020-2025 Alex2772 and Contributors
#
#  SPDX-License-Identifier: MPL-2.0
#
#  This Source Code Form is subject to the terms of the Mozilla Public
#  License, v. 2.0. If a copy of the MPL was not distributed with this
#  file, You can obtain one at http://mozilla.org/MPL/2.0/.

# The sources of libunibreak (Unicode line and word breaking), a dependency of regfx. regfx compiles them itself, so
# the package holds sources and sets libunibreak_ROOT, as the import of regfx's own build does. ConanCenter has no
# recipe of it.

import os

from conan import ConanFile
from conan.tools.files import copy, save
from conan.tools.scm import Git


class LibunibreakRecipe(ConanFile):
    name = "libunibreak"
    version = "8.0"
    license = "Zlib"
    url = "https://github.com/adah1972/libunibreak"
    description = "Unicode line and word breaking (sources)"
    package_type = "header-library"
    no_copy_source = True

    def source(self):
        git = Git(self)
        git.clone(self.url, target=".")
        git.checkout("libunibreak_" + self.version.replace(".", "_"))

    def package_id(self):
        self.info.clear()

    def package(self):
        copy(self, "LICENCE", self.source_folder, os.path.join(self.package_folder, "licenses"))
        copy(self, "*.c", os.path.join(self.source_folder, "src"), os.path.join(self.package_folder, "src"))
        copy(self, "*.h", os.path.join(self.source_folder, "src"), os.path.join(self.package_folder, "src"))
        save(self, os.path.join(self.package_folder, "cmake", "libunibreak-root.cmake"),
             # a cache variable: find_package is called from a function (auib_import) whose variables are lost
             'get_filename_component(_libunibreak_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)\n'
             'set(libunibreak_ROOT "${_libunibreak_root}" CACHE INTERNAL "" FORCE)\n')

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "libunibreak")
        self.cpp_info.set_property("cmake_build_modules", ["cmake/libunibreak-root.cmake"])
        self.cpp_info.includedirs = ["src"]
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
