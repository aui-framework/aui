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

#include <AUI/Render/Regfx/RegfxFrameRenderer.h>
#include <AUI/Platform/Regfx/RegfxVulkan.h>
#include <AUI/Platform/Regfx/RegfxD3D12.h>
#include <AUI/Platform/Regfx/RegfxGL.h>
#include "RegfxRenderingContextWin32.h"

#include <AUI/Platform/AWindow.h>
#include <AUI/Common/AException.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <glad/glad_wgl.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan_win32.h>

namespace {
static const ALogCategory LOG_TAG { "RegfxWin32" };

// The WGL context is shared by the windows (same as the pixel format).
HGLRC gHglrc = nullptr;
int gPixelFormat = 0;
PIXELFORMATDESCRIPTOR gPfd {};
bool gContextEs = false;
HDC gCurrentDc = nullptr;

constexpr int WGL_CONTEXT_ES2_PROFILE_BIT = 0x00000004;   // WGL_EXT_create_context_es2_profile

void* glLoader(const char* name) {
    if (auto p = reinterpret_cast<void*>(wglGetProcAddress(name))) {
        const auto v = reinterpret_cast<intptr_t>(p);
        if (v != 1 && v != 2 && v != 3 && v != -1) {
            return p;
        }
    }
    static HMODULE opengl32 = LoadLibraryA("opengl32.dll");
    return reinterpret_cast<void*>(GetProcAddress(opengl32, name));
}
}   // namespace

RegfxRenderingContextWin32::RegfxRenderingContextWin32(ARenderingContextOptions::Regfx::Api api) : mApi(api) {}

RegfxRenderingContextWin32::~RegfxRenderingContextWin32() {
    mFrame.reset();
    mVulkan.reset();
    mD3D12.reset();
    mGL.reset();
}

AString RegfxRenderingContextWin32::rendererName() const {
    using Api = ARenderingContextOptions::Regfx::Api;
    switch (mApi) {
        case Api::VULKAN: return "regfx / Vulkan";
        case Api::D3D12: return "regfx / Direct3D 12";
        case Api::OPENGL: return "regfx / OpenGL";
        case Api::OPENGL_ES: return "regfx / OpenGL ES";
        default: return "regfx";
    }
}

IRenderer& RegfxRenderingContextWin32::renderer() {
    return mFrame->renderer();
}

IRendererBackend& RegfxRenderingContextWin32::backend() {
    return mFrame->backend();
}

ACanvas& RegfxRenderingContextWin32::canvas() {
    return mFrame->canvas();
}

int RegfxRenderingContextWin32::swapInterval() const {
    return mSwapInterval;
}

void RegfxRenderingContextWin32::setSwapInterval(int interval) {
    if (interval < 0) {
        throw AException("Swap interval must be non-negative");
    }
    mSwapInterval = interval;
    if (mVulkan) {
        mVulkan->setVsync(interval > 0);
    } else if (mD3D12) {
        mD3D12->setVsync(interval > 0);
    } else if (mGL && GLAD_WGL_EXT_swap_control) {
        makeGlCurrent();
        wglSwapIntervalEXT(interval);
    }
}

void RegfxRenderingContextWin32::makeGlCurrent() {
    if (!mGL) {
        return;
    }
    if (gCurrentDc != mWindowDC) {
        gCurrentDc = mWindowDC;
        wglMakeCurrent(mWindowDC, gHglrc);
    }
}

void RegfxRenderingContextWin32::init(const Init& init) {
    CommonRenderingContext::init(init);
    using Api = ARenderingContextOptions::Regfx::Api;
    HWND hwnd = init.window.nativeHandle();
    mHwnd = hwnd;

    switch (mApi) {
        case Api::VULKAN: {
            RegfxVulkanSurfaceFactory factory;
            factory.instanceExtensions = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME };
            factory.createSurface = [=](VkInstance instance, PFN_vkGetInstanceProcAddr proc) -> VkSurfaceKHR {
                auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(proc(instance, "vkCreateWin32SurfaceKHR"));
                if (!create) {
                    return VK_NULL_HANDLE;
                }
                VkWin32SurfaceCreateInfoKHR info { VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
                info.hinstance = GetModuleHandle(nullptr);
                info.hwnd = hwnd;
                VkSurfaceKHR surface = VK_NULL_HANDLE;
                return create(instance, &info, nullptr, &surface) == VK_SUCCESS ? surface : VK_NULL_HANDLE;
            };
            factory.supportsPresentation = [](VkInstance instance, VkPhysicalDevice device, uint32_t family,
                                              PFN_vkGetInstanceProcAddr proc) {
                auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceWin32PresentationSupportKHR>(
                    proc(instance, "vkGetPhysicalDeviceWin32PresentationSupportKHR"));
                return query && query(device, family) == VK_TRUE;
            };
            mVulkan = RegfxVulkanPresenter::make(factory);
            mFrame = std::make_unique<RegfxFrameRenderer>(mVulkan->runtime());
            break;
        }
        case Api::D3D12:
            mD3D12 = RegfxD3D12Presenter::make(hwnd);
            mFrame = std::make_unique<RegfxFrameRenderer>(mD3D12->runtime());
            break;
        case Api::OPENGL:
        case Api::OPENGL_ES: {
            const bool es = mApi == Api::OPENGL_ES;
            if (!gHglrc) {
                // temporary context to get the WGL extensions
                PIXELFORMATDESCRIPTOR pfd {};
                pfd.nSize = sizeof(pfd);
                pfd.nVersion = 1;
                pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_DOUBLEBUFFER | PFD_SUPPORT_OPENGL;
                pfd.iPixelType = PFD_TYPE_RGBA;
                pfd.cColorBits = 32;
                pfd.cStencilBits = 8;
                const int format = ChoosePixelFormat(mWindowDC, &pfd);
                SetPixelFormat(mWindowDC, format, &pfd);
                HGLRC temp = wglCreateContext(mWindowDC);
                wglMakeCurrent(mWindowDC, temp);
                const bool wgl = gladLoadWGL(mWindowDC) != 0 && wglChoosePixelFormatARB && wglCreateContextAttribsARB;
                wglMakeCurrent(nullptr, nullptr);
                wglDeleteContext(temp);
                if (!wgl) {
                    throw AException("regfx: WGL_ARB_create_context is not available");
                }
                gPixelFormat = format;
                gPfd = pfd;
                const int contextAttribs[] = {
                    WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
                    WGL_CONTEXT_MINOR_VERSION_ARB, es ? 0 : 3,
                    WGL_CONTEXT_PROFILE_MASK_ARB, es ? WGL_CONTEXT_ES2_PROFILE_BIT : WGL_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB,
                    0,
                };
                gHglrc = wglCreateContextAttribsARB(mWindowDC, nullptr, contextAttribs);
                if (!gHglrc) {
                    throw AException(es ? "regfx: unable to create an OpenGL ES context"
                                        : "regfx: unable to create an OpenGL context");
                }
                gContextEs = es;
            } else {
                if (gContextEs != es) {
                    throw AException("regfx: OpenGL and OpenGL ES windows can't be mixed");
                }
                SetPixelFormat(mWindowDC, gPixelFormat, &gPfd);
            }
            gCurrentDc = nullptr;
            mGL.reset();
            // makeGlCurrent needs mGL: make current directly the first time
            wglMakeCurrent(mWindowDC, gHglrc);
            gCurrentDc = mWindowDC;
            mGL = RegfxGLPresenter::make(glLoader);
            mFrame = std::make_unique<RegfxFrameRenderer>(mGL->runtime());
            break;
        }
        default:
            throw AException("regfx: this graphics API is not supported on Windows");
    }
    setSwapInterval((ARenderingContextOptions::get().flags & ARenderContextFlags::NO_VSYNC) ==
                            ARenderContextFlags::DEFAULT
                        ? 1
                        : 0);
    aui::logger().info(LOG_TAG) << "regfx is ready";
}

void RegfxRenderingContextWin32::destroyNativeWindow(ASurface& window) {
    makeGlCurrent();
    mFrame.reset();
    mVulkan.reset();
    mD3D12.reset();
    mGL.reset();
    if (gCurrentDc == mWindowDC) {
        wglMakeCurrent(nullptr, nullptr);
        gCurrentDc = nullptr;
    }
    CommonRenderingContext::destroyNativeWindow(window);
}

void RegfxRenderingContextWin32::beginResize(ASurface&) {
    makeGlCurrent();
}

void RegfxRenderingContextWin32::recoverD3D12() {
    aui::logger().warn(LOG_TAG) << "Direct3D 12 device is lost; recreating the device and the swapchain";
    // the swapchain of the window has to go before a new one is made for the same HWND
    mFrame.reset();
    mD3D12.reset();
    mD3D12 = RegfxD3D12Presenter::make(mHwnd);
    mFrame = std::make_unique<RegfxFrameRenderer>(mD3D12->runtime());
    mD3D12->setVsync(mSwapInterval > 0);
    aui::logger().info(LOG_TAG) << "regfx (Direct3D 12) is back";
}

void RegfxRenderingContextWin32::beginPaint(ASurface& window) {
    CommonRenderingContext::beginPaint(window);
    if (mD3D12 && mD3D12->isLost()) {
        recoverD3D12();
    }
    makeGlCurrent();
    mFrame->begin(window.getSize());
}

void RegfxRenderingContextWin32::endPaint(ASurface& window) {
    if (mVulkan) {
        auto target = mVulkan->acquire(window.getSize());
        mFrame->end(target);
        if (target) {
            mVulkan->present();
        }
    } else if (mD3D12) {
        auto target = mD3D12->acquire(window.getSize());
        mFrame->end(target);
        if (target) {
            mD3D12->present();
        }
        if (mD3D12->isLost()) {
            // this frame is gone; draw the next one with a new device
            window.redraw();
        }
    } else if (mGL) {
        mFrame->end(mGL->acquire(window.getSize()), true);
        SwapBuffers(mWindowDC);
    }
    CommonRenderingContext::endPaint(window);
}

AImage RegfxRenderingContextWin32::makeScreenshot() {
    makeGlCurrent();
    return mFrame->screenshot();
}
