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

#include "OpenGLRenderingContextX11.h"

#include "PlatformAbstractionX11.h"

#include "AUI/Common/AString.h"
#include "AUI/Platform/ARenderingContextOptions.h"
#include "AUI/Platform/AWindow.h"
#include "AUI/Platform/IRenderingContext.h"
#include "AUI/Platform/OpenGLRenderingContext.h"
#include "AUI/Util/kAUI.h"

#include <dlfcn.h>
#include <vector>

/* Typedef for the GL 3.0 context creation function */
typedef GLXContext (*PFNGLXCREATECONTEXTATTRIBSARBPROC)(
    Display* dpy, GLXFBConfig config, GLXContext share_context, Bool direct, const int* attrib_list);
static PFNGLXCREATECONTEXTATTRIBSARBPROC glXCreateContextAttribsARB = nullptr;

typedef void (*PFNGLXSWAPINTERVALEXTPROC)(Display* dpy, GLXDrawable drawable, int interval);
static PFNGLXSWAPINTERVALEXTPROC glXSwapIntervalEXT = nullptr;

// Pointer is borrowed in OpenGLRenderingContextX11::OpenGLRenderingContextX11 till OpenGLRenderingContextX11::~OpenGLRenderingContextX11. AWindow owns a rendering context exclusively; On event of destruction of AWindow, the underlying OpenGLRenderingContextX11 will be destroyed, thus, eliminating possibility of a dangling pointer.
static std::vector<AWindow*> gVsyncTargets;
static bool gVsyncSupported = false;
static int gRequestedSwapInterval = 1;

GLXContext OpenGLRenderingContextX11::ourContext = nullptr;

void* AUI_GLX_HANDLE = nullptr;

void OpenGLRenderingContextX11::init(const IRenderingContext::Init& init) {
    PlatformAbstractionX11::ensureXLibInitialized();
    static XSetWindowAttributes swa;
    static XVisualInfo* vi;
    static GLXFBConfig bestFbc;
    if (ourContext == nullptr) {
        //static const char* NAMES[] = {"libGL.so.1", "libGL.so"};
//
        //GLADloadproc gladGetProcAddressPtr = nullptr;
//
        //for (unsigned index = 0; index < std::size(NAMES); index++) {
        //    AUI_GLX_HANDLE = dlopen(NAMES[index], RTLD_NOW | RTLD_GLOBAL);
        //    if (AUI_GLX_HANDLE) {
        //        gladGetProcAddressPtr = (GLADloadproc)dlsym(AUI_GLX_HANDLE, "glXGetProcAddressARB");
        //        if (gladGetProcAddressPtr) {
        //            break;
        //        }
        //    }
        //}

        //if (!gladLoadGLXLoader(gladGetProcAddressPtr, nullptr, 0)) {
        //    return;
        //}

        glXCreateContextAttribsARB = reinterpret_cast<PFNGLXCREATECONTEXTATTRIBSARBPROC>(
            glXGetProcAddress(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));

        GLint att[] = {
            GLX_X_RENDERABLE,
            True,   // 1
            GLX_DRAWABLE_TYPE,
            GLX_WINDOW_BIT,   // 3
            GLX_RENDER_TYPE,
            GLX_RGBA_BIT,   // 5
            GLX_X_VISUAL_TYPE,
            GLX_TRUE_COLOR,   // 7
            GLX_RED_SIZE,
            8,   // 9
            GLX_GREEN_SIZE,
            8,   // 11
            GLX_BLUE_SIZE,
            8,   // 13
            GLX_ALPHA_SIZE,
            8,   // 15
            GLX_DEPTH_SIZE,
            24,
            GLX_STENCIL_SIZE,
            8,
            GLX_DOUBLEBUFFER,
            true,
            GLX_STENCIL_SIZE,
            8,
            GLX_SAMPLE_BUFFERS,
            0,
            GLX_SAMPLES,
            0,
            None
        };

        int fbcount;
        GLXFBConfig* fbc = glXChooseFBConfig(
            PlatformAbstractionX11::ourDisplay, DefaultScreen(PlatformAbstractionX11::ourDisplay), att, &fbcount);

        if (fbc == nullptr || fbcount <= 0) {
            // try to reduce system requirements
            size_t indexToReduce = std::size(att) - 2;
            do {
                ALogger::warn("[OpenGL compatibility] Reduced OpenGL requirements: pass {}"_format(
                    (std::size(att) - indexToReduce) / 2 - 1));
                att[indexToReduce] = 0;
                indexToReduce -= 2;
                fbc = glXChooseFBConfig(
                    PlatformAbstractionX11::ourDisplay, DefaultScreen(PlatformAbstractionX11::ourDisplay), att,
                    &fbcount);
            } while ((fbc == nullptr || fbcount <= 0) && indexToReduce > 13);   // up to GLX_BLUE_SIZE

            if (fbc == nullptr || fbcount <= 0) {
                // try to disable rgba.
                att[5] = 0;
                ALogger::warn("[OpenGL compatibility] Disabled RGBA");
                fbc = glXChooseFBConfig(
                    PlatformAbstractionX11::ourDisplay, DefaultScreen(PlatformAbstractionX11::ourDisplay), att,
                    &fbcount);

                if (fbc == nullptr || fbcount <= 0) {
                    // use default attribs
                    ALogger::warn("[OpenGL compatibility] Using default attribs");
                    glXChooseFBConfig(
                        PlatformAbstractionX11::ourDisplay, DefaultScreen(PlatformAbstractionX11::ourDisplay), nullptr,
                        &fbcount);
                    if (fbc == nullptr || fbcount <= 0) {
                        // giving up.
                        ALogger::err("[OpenGL compatibility] System hardware is not supported. Giving up.");
                        exit(-1);
                    }
                }
            }
        }

        int best_fbc = 0;

        for (int i = 0; i < fbcount; ++i) {
            vi = glXGetVisualFromFBConfig(PlatformAbstractionX11::ourDisplay, fbc[i]);
            if (vi) {
                int samples;
                glXGetFBConfigAttrib(PlatformAbstractionX11::ourDisplay, fbc[i], GLX_SAMPLES, &samples);
                if (samples == 0) {
                    best_fbc = i;
                    break;
                }
            }
            XFree(vi);
        }

        bestFbc = fbc[best_fbc];

        // Be sure to free the FBConfig list allocated by glXChooseFBConfig()
        XFree(fbc);

        // Get a visual
        vi = glXGetVisualFromFBConfig(PlatformAbstractionX11::ourDisplay, bestFbc);
        auto cmap = XCreateColormap(
            PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::ourScreen->root, vi->visual, AllocNone);
        swa.colormap = cmap;
        swa.event_mask =
            ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | StructureNotifyMask |
            PointerMotionMask | StructureNotifyMask | PropertyChangeMask | StructureNotifyMask | FocusChangeMask;
        if (glXCreateContextAttribsARB) {
            int attribList[] = {
                GLX_CONTEXT_MAJOR_VERSION_ARB,
                3,
                GLX_CONTEXT_MINOR_VERSION_ARB,
                3,
                GLX_CONTEXT_PROFILE_MASK_ARB,
                GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB,
                None,
            };
            ourContext =
                glXCreateContextAttribsARB(PlatformAbstractionX11::ourDisplay, bestFbc, nullptr, true, attribList);
        } else {
            ALogger::warn("OpenGLRenderingContext") << "glXCreateContextAttribsARB is not available";
            ourContext = glXCreateContext(PlatformAbstractionX11::ourDisplay, vi, nullptr, true);
        }
    }
    xInitNativeWindow(init, swa, vi);
    mGlxWindow = glXCreateWindow(PlatformAbstractionX11::ourDisplay, bestFbc, PlatformAbstractionX11::nativeHandle(init.window), nullptr);
    glXMakeCurrent(PlatformAbstractionX11::ourDisplay, mGlxWindow, ourContext);

    if (!OpenGLBackend::loadGL((OpenGLBackend::GLLoadProc)glXGetProcAddressARB)) {
        throw AException("glad load failed");
    }
    ALogger::info("OpenGL context is ready");

    if (init.parent) {
        XSetTransientForHint(PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::nativeHandle(init.window), PlatformAbstractionX11::nativeHandle(*init.parent));
    }

    // vsync
    AUI_DO_ONCE {
        glXSwapIntervalEXT = reinterpret_cast<PFNGLXSWAPINTERVALEXTPROC>(
            glXGetProcAddress(reinterpret_cast<const GLubyte*>("glXSwapIntervalEXT")));
        const char* extensions = glXQueryExtensionsString(
            PlatformAbstractionX11::ourDisplay, DefaultScreen(PlatformAbstractionX11::ourDisplay));
        gVsyncSupported = glXSwapIntervalEXT and extensions and AString{extensions}.contains("GLX_EXT_swap_control");
        gRequestedSwapInterval =
            (ARenderingContextOptions::get().flags & ARenderContextFlags::NO_VSYNC) == ARenderContextFlags::DEFAULT ? 1 : 0;
    }
    mRenderer = ourRenderer();
    mCanvas = std::make_unique<ADisplayListCanvas>(mDrawList, *mRenderer);
    mRendererWrapper = std::make_unique<AUIRenderer>(*mCanvas, *mRenderer);
    if (gVsyncSupported) {
        mUpdateVsync = true;
        applyVsyncState();
        gVsyncTargets.push_back(&init.window);
    }
}

void OpenGLRenderingContextX11::destroyNativeWindow(ASurface& window) {
    std::erase(gVsyncTargets, dynamic_cast<AWindow*>(&window));
    if (mGlxWindow != None) {
        glXDestroyWindow(PlatformAbstractionX11::ourDisplay, mGlxWindow);
        mGlxWindow = None;
    }
    xDestroyNativeWindow(window);
}

void OpenGLRenderingContextX11::beginPaint(ASurface& window) {
    // order is intentional
    if (mGlxWindow != None) {
        glXMakeCurrent(PlatformAbstractionX11::ourDisplay, mGlxWindow, ourContext);
    }
    applyVsyncState();
    OpenGLRenderingContext::beginPaint(window);
}

void OpenGLRenderingContextX11::endPaint(ASurface& window) {
    OpenGLRenderingContext::endPaint(window);
    if (mGlxWindow != None) {
        glXSwapBuffers(PlatformAbstractionX11::ourDisplay, mGlxWindow);
    }
}

void OpenGLRenderingContextX11::beginResize(ASurface& window) {
    OpenGLRenderingContext::beginResize(window);
    if (mGlxWindow != None) {
        glXMakeCurrent(PlatformAbstractionX11::ourDisplay, mGlxWindow, ourContext);
    }
}

bool OpenGLRenderingContextX11::isVsyncSupported() const noexcept {
    return gVsyncSupported;
}

int OpenGLRenderingContextX11::swapInterval() const {
    if (not isVsyncSupported()) {
        throw AException("VSync is unsupported");
    }
    return mSwapInterval;
}

void OpenGLRenderingContextX11::setSwapInterval(int interval) {
    if (not isVsyncSupported()) {
        throw AException("VSync is unsupported");
    }
    if (interval < 0) {
        throw AException("Swap interval must be non-negative");
    }
    gRequestedSwapInterval = interval;
    updateVsyncTargets();
}

void OpenGLRenderingContextX11::updateVsyncTargets() {
    for (auto* window : gVsyncTargets) {
        if (auto* context = dynamic_cast<OpenGLRenderingContextX11*>(window->getRenderingContext().get())) {
            context->mUpdateVsync = true;
            window->flagRedraw();
        }
    }
}

void OpenGLRenderingContextX11::applyVsyncState() {
    if (not mUpdateVsync) {
        return;
    }
    mUpdateVsync = false;
    glXSwapIntervalEXT(PlatformAbstractionX11::ourDisplay, mGlxWindow, gRequestedSwapInterval);
    unsigned int interval = 0;
    glXQueryDrawable(PlatformAbstractionX11::ourDisplay, mGlxWindow, GLX_SWAP_INTERVAL_EXT, &interval);
    mSwapInterval = static_cast<int>(interval);
}
