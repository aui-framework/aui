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
#include <AUI/Render/ARender/GL/IOpenGLObserver.h>

namespace {
_weak<RegfxRuntime> gRuntimeWeak;
RegfxGLPresenter::LoadProc gLoader = nullptr;

/// regfx loads GL itself; an observer (frame capture) may want its calls to go through AUI's glad
void* resolve(const char* name) {
    if (const auto& observer = gl::IOpenGLObserver::current()) {
        if (auto forwarder = observer->forwarder(name)) {
            return forwarder;
        }
    }
    return gLoader(name);
}
}   // namespace

_unique<RegfxGLPresenter> RegfxGLPresenter::make(LoadProc loader, RegfxRuntime::ContextScope contextScope) {
    auto result = _unique<RegfxGLPresenter>(new RegfxGLPresenter);
    if (auto existing = gRuntimeWeak.lock()) {
        result->mRuntime = std::move(existing);
    } else {
        // AUI's glad goes first: the forwarders of resolve() call it
        OpenGLBackend::loadGL(loader);
        // sampler objects are core in OpenGL ES 3.0, but the loader takes them for OpenGL 3.3 and leaves them null
        // there; enqueueGlCallback needs glBindSampler
        if (!glad_glBindSampler) {
            glad_glBindSampler = reinterpret_cast<PFNGLBINDSAMPLERPROC>(loader("glBindSampler"));
        }
        if (const auto& observer = gl::IOpenGLObserver::current()) {
            observer->onContextCreated();
        }
        gLoader = loader;
        std::unique_ptr<regfx::Device> device(regfx::GLDevice::Create(resolve));
        if (!device) {
            throw AException("regfx: unable to create an OpenGL device");
        }
        result->mRuntime = RegfxRuntime::make(std::move(device), nullptr, contextScope);
        gRuntimeWeak = result->mRuntime;
    }
    result->mEs = static_cast<regfx::GLDevice&>(result->mRuntime->device()).isES();
    // raw OpenGL calls of ACanvas::enqueueGlCallback
    OpenGLBackend::setES(result->mEs);
    return result;
}

regfx::Arc<regfx::Texture> RegfxGLPresenter::acquire(glm::uvec2 size, unsigned framebuffer) {
    return static_cast<regfx::GLDevice&>(mRuntime->device())
        .wrapFramebuffer(framebuffer, regfx::Ownership::Borrowed, { size.x, size.y });
}
