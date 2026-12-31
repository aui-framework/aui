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

// regfx first: X11 headers define None/Always macros
#include <AUI/Render/Regfx/RegfxFrameRenderer.h>
#include <AUI/Platform/Regfx/RegfxGL.h>
#include "RegfxGLRenderingContextX11.h"

#include "PlatformAbstractionX11.h"
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Logging/ALogger.h>
#include <GL/glx.h>

namespace {
using CreateContextAttribs = GLXContext (*)(Display*, GLXFBConfig, GLXContext, Bool, const int*);
using SwapIntervalExt = void (*)(Display*, GLXDrawable, int);

GLXContext gContext = nullptr;
GLXFBConfig gFbConfig = nullptr;
bool gContextEs = false;
}   // namespace

RegfxGLRenderingContextX11::RegfxGLRenderingContextX11(bool es) : mEs(es) {}

RegfxGLRenderingContextX11::~RegfxGLRenderingContextX11() {
    mFrame.reset();
    mPresenter.reset();
}

IRenderer& RegfxGLRenderingContextX11::renderer() {
    return mFrame->renderer();
}

IRendererBackend& RegfxGLRenderingContextX11::backend() {
    return mFrame->backend();
}

ACanvas& RegfxGLRenderingContextX11::canvas() {
    return mFrame->canvas();
}

bool RegfxGLRenderingContextX11::isVsyncSupported() const noexcept {
    return glXGetProcAddress(reinterpret_cast<const GLubyte*>("glXSwapIntervalEXT")) != nullptr;
}

int RegfxGLRenderingContextX11::swapInterval() const {
    return mSwapInterval;
}

void RegfxGLRenderingContextX11::setSwapInterval(int interval) {
    if (interval < 0) {
        throw AException("Swap interval must be non-negative");
    }
    mSwapInterval = interval;
    if (auto f = reinterpret_cast<SwapIntervalExt>(
            glXGetProcAddress(reinterpret_cast<const GLubyte*>("glXSwapIntervalEXT")))) {
        makeCurrent();
        f(PlatformAbstractionX11::ourDisplay, mGlxWindow, interval);
    }
}

void RegfxGLRenderingContextX11::makeCurrent() {
    if (mGlxWindow) {
        glXMakeCurrent(PlatformAbstractionX11::ourDisplay, mGlxWindow, gContext);
    }
}

void RegfxGLRenderingContextX11::init(const Init& init) {
    PlatformAbstractionX11::ensureXLibInitialized();
    Display* display = PlatformAbstractionX11::ourDisplay;

    static XSetWindowAttributes swa;
    static XVisualInfo* vi = nullptr;
    if (!gContext) {
        const int attributes[] = {
            GLX_X_RENDERABLE, True,
            GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
            GLX_RENDER_TYPE, GLX_RGBA_BIT,
            GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
            GLX_RED_SIZE, 8,
            GLX_GREEN_SIZE, 8,
            GLX_BLUE_SIZE, 8,
            GLX_ALPHA_SIZE, 8,
            GLX_DOUBLEBUFFER, True,
            None,
        };
        int count = 0;
        GLXFBConfig* configs = glXChooseFBConfig(display, DefaultScreen(display), attributes, &count);
        if (!configs || count <= 0) {
            throw AException("regfx: no suitable GLX framebuffer configuration");
        }
        gFbConfig = configs[0];
        XFree(configs);

        vi = glXGetVisualFromFBConfig(display, gFbConfig);
        if (!vi) {
            throw AException("regfx: no visual for the GLX framebuffer configuration");
        }
        swa.colormap = XCreateColormap(display, PlatformAbstractionX11::ourScreen->root, vi->visual, AllocNone);
        swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                         StructureNotifyMask | PointerMotionMask | PropertyChangeMask | FocusChangeMask;

        auto create = reinterpret_cast<CreateContextAttribs>(
            glXGetProcAddress(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
        if (!create) {
            throw AException("regfx: glXCreateContextAttribsARB is not available");
        }
        if (mEs) {
            // GLX_EXT_create_context_es2_profile covers ES 3.x as well
            const int es[] = {
                GLX_CONTEXT_MAJOR_VERSION_ARB, 3,
                GLX_CONTEXT_MINOR_VERSION_ARB, 0,
                GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_ES2_PROFILE_BIT_EXT,
                None,
            };
            gContext = create(display, gFbConfig, nullptr, True, es);
        } else {
            // compatibility profile: raw OpenGL of ACanvas::enqueueGlCallback may rely on the default VAO, as with ARender
            const int core[] = {
                GLX_CONTEXT_MAJOR_VERSION_ARB, 3,
                GLX_CONTEXT_MINOR_VERSION_ARB, 3,
                GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB,
                None,
            };
            gContext = create(display, gFbConfig, nullptr, True, core);
        }
        if (!gContext) {
            throw AException(mEs ? "regfx: unable to create an OpenGL ES context"
                                 : "regfx: unable to create an OpenGL context");
        }
        gContextEs = mEs;
    } else if (gContextEs != mEs) {
        throw AException("regfx: OpenGL and OpenGL ES windows can't be mixed");
    }

    xInitNativeWindow(init, swa, vi);
    mGlxWindow = glXCreateWindow(display, gFbConfig, PlatformAbstractionX11::nativeHandle(init.window), nullptr);
    makeCurrent();

    mPresenter = RegfxGLPresenter::make(
        [](const char* name) { return reinterpret_cast<void*>(glXGetProcAddress(reinterpret_cast<const GLubyte*>(name))); });
    mFrame = std::make_unique<RegfxFrameRenderer>(mPresenter->runtime());
    if ((ARenderingContextOptions::get().flags & ARenderContextFlags::NO_VSYNC) != ARenderContextFlags::DEFAULT) {
        setSwapInterval(0);
    } else {
        setSwapInterval(1);
    }
    aui::logger().info("RegfxGL") << "regfx (" << (mEs ? "OpenGL ES" : "OpenGL") << ") is ready";
}

void RegfxGLRenderingContextX11::destroyNativeWindow(ASurface& window) {
    makeCurrent();
    mFrame.reset();
    mPresenter.reset();
    if (mGlxWindow) {
        glXMakeCurrent(PlatformAbstractionX11::ourDisplay, None, nullptr);
        glXDestroyWindow(PlatformAbstractionX11::ourDisplay, mGlxWindow);
        mGlxWindow = 0;
    }
    xDestroyNativeWindow(window);
}

void RegfxGLRenderingContextX11::beginResize(ASurface& window) {
    makeCurrent();
}

void RegfxGLRenderingContextX11::beginPaint(ASurface& window) {
    makeCurrent();
    CommonRenderingContext::beginPaint(window);
    mFrame->begin(window.getSize());
}

void RegfxGLRenderingContextX11::endPaint(ASurface& window) {
    auto target = mPresenter->acquire(window.getSize());
    mFrame->end(target, true);
    glXSwapBuffers(PlatformAbstractionX11::ourDisplay, mGlxWindow);
    CommonRenderingContext::endPaint(window);
}

AImage RegfxGLRenderingContextX11::makeScreenshot() {
    makeCurrent();
    return mFrame->screenshot();
}
