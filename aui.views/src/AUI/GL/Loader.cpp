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

namespace {
bool gEs = false;
}

void gl::load(LoadProc loader, bool es) {
    gladLoadGLLoader(loader);
    // sampler objects are core in OpenGL ES 3.0, but glad takes them for OpenGL 3.3 and leaves them null there
    if (!glad_glBindSampler) {
        glad_glBindSampler = reinterpret_cast<PFNGLBINDSAMPLERPROC>(loader("glBindSampler"));
    }
    setES(es);
}

void gl::setES(bool es) { gEs = es; }

bool gl::isES() noexcept { return gEs; }
