// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <AUI/Render/Regfx/RegfxFrameRenderer.h>
#include "RegfxExternalGLContext.h"
#include "RegfxGL.h"

#include <AUI/GL/gl.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Logging/ALogger.h>

#if AUI_PLATFORM_ANDROID
#include <EGL/egl.h>
#elif AUI_PLATFORM_IOS
#include <dlfcn.h>
#elif AUI_PLATFORM_EMSCRIPTEN
#include <emscripten/html5.h>
#include <emscripten/html5_webgl.h>
#endif

#if AUI_PLATFORM_EMSCRIPTEN
namespace aui::emscripten {
void applySize(ASurface* window, glm::dvec2 size);
}
#endif

RegfxExternalGLContext::RegfxExternalGLContext(gl::LoadProc loader, bool overContent) : mOverContent(overContent) {
    mPresenter = RegfxGLPresenter::make(loader);
    mFrame = std::make_unique<RegfxFrameRenderer>(mPresenter->runtime());
}

RegfxExternalGLContext::~RegfxExternalGLContext() {
    mFrame.reset();
    mPresenter.reset();
}

AString RegfxExternalGLContext::rendererName() const { return mPresenter->isES() ? "regfx / OpenGL ES" : "regfx / OpenGL"; }

IRenderer& RegfxExternalGLContext::renderer() { return mFrame->renderer(); }

IRendererBackend& RegfxExternalGLContext::backend() { return mFrame->backend(); }

ACanvas& RegfxExternalGLContext::canvas() { return mFrame->canvas(); }

void RegfxExternalGLContext::beginPaint(ASurface& window) {
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &mFramebuffer);
    mFrame->begin(window.getSize());
    if (mOverContent) {
        // the host draws under the UI every frame, and the UI is redrawn whole
        mFrame->canvas().clear(AColor::TRANSPARENT_BLACK);
    }
}

void RegfxExternalGLContext::endPaint(ASurface& window) {
    mFrame->end(mPresenter->acquire(window.getSize(), unsigned(mFramebuffer)), true, mOverContent);
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(mFramebuffer));
}

AImage RegfxExternalGLContext::makeScreenshot() { return mFrame->screenshot(); }

#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN
_unique<IRenderingContext> makeRegfxPlatformContext(const IRenderingContext::Init& init) {
#if AUI_PLATFORM_ANDROID
    // GLSurfaceView of AuiView has made the context current
    gl::LoadProc loader = [](const char* name) { return reinterpret_cast<void*>(eglGetProcAddress(name)); };
#elif AUI_PLATFORM_IOS
    // AUIView has made the context current
    gl::LoadProc loader = [](const char* name) { return dlsym(RTLD_DEFAULT, name); };
#else
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.alpha = true;
    attributes.depth = false;
    attributes.stencil = false;
    attributes.antialias = false;
    attributes.majorVersion = 2;
    // otherwise the canvas is cleared once presented and a partial redraw loses the rest of the frame
    attributes.preserveDrawingBuffer = true;
    const auto context = emscripten_webgl_create_context("#canvas", &attributes);
    if (context <= 0) {
        throw AException("regfx: WebGL 2 is not available");
    }
    emscripten_webgl_make_context_current(context);
    gl::LoadProc loader = [](const char* name) {
        return reinterpret_cast<void*>(emscripten_webgl_get_proc_address(name));
    };
    glm::dvec2 size;
    emscripten_get_element_css_size("#canvas", &size.x, &size.y);
    aui::emscripten::applySize(&init.window, size);
    init.window.updateDpi();
#endif
    auto result = std::make_unique<RegfxExternalGLContext>(loader, false);
    aui::logger().info("RegfxGL") << "regfx (OpenGL ES) is ready";
    return result;
}
#endif
