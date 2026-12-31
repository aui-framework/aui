// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "Loader.h"
#include "gl.h"

#include <string_view>

namespace {
bool gEs = false;
}

void gl::load(LoadProc loader, bool es) {
    gladLoadGLLoader(loader);
    // In glad's OpenGL API the core functions of OpenGL ES 3.0 (i.e., glClearDepthf, instanced draws, uniform
    // buffers, samplers) are spread over later desktop versions and extensions, so they stay null on an ES context.
    // Take them by the GLES2 API, which shares the storage, as the platform implementations did before regfx.
    if (glGetString) {
        if (const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION))) {
            if (std::string_view(version).find("OpenGL ES") != std::string_view::npos) {
                gladLoadGLES2Loader(loader);
            }
        }
    }
    setES(es);
}

void gl::setES(bool es) { gEs = es; }

bool gl::isES() noexcept { return gEs; }
