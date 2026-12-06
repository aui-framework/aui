/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "RegfxGL.h"

#include <AUI/Common/AException.h>
#include <regfx/backend_gl.hpp>
#include <AUI/Render/ARender/GL/OpenGLBackend.hpp>

namespace {
_weak<RegfxRuntime> gRuntimeWeak;
}

_unique<RegfxGLPresenter> RegfxGLPresenter::make(LoadProc loader) {
    auto result = _unique<RegfxGLPresenter>(new RegfxGLPresenter);
    if (auto existing = gRuntimeWeak.lock()) {
        result->mRuntime = std::move(existing);
    } else {
        std::unique_ptr<regfx::Device> device(regfx::GLDevice::Create(loader));
        if (!device) {
            throw AException("regfx: unable to create an OpenGL device");
        }
        result->mRuntime = RegfxRuntime::make(std::move(device));
        gRuntimeWeak = result->mRuntime;
    }
    result->mEs = static_cast<regfx::GLDevice&>(result->mRuntime->device()).isES();
    // raw OpenGL calls of ACanvas::enqueueGlCallback
    OpenGLBackend::loadGL(loader, result->mEs);
    return result;
}

regfx::Arc<regfx::Texture> RegfxGLPresenter::acquire(glm::uvec2 size) {
    return static_cast<regfx::GLDevice&>(mRuntime->device())
        .wrapFramebuffer(0, regfx::Ownership::Borrowed, { size.x, size.y });
}
