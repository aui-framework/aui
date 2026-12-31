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
#include <AUI/Platform/Regfx/RegfxVulkan.h>
#include "RegfxVulkanRenderingContextX11.h"

#include "PlatformAbstractionX11.h"
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Logging/ALogger.h>
#define VK_USE_PLATFORM_XLIB_KHR
#include <vulkan/vulkan_xlib.h>

RegfxVulkanRenderingContextX11::RegfxVulkanRenderingContextX11() = default;

IRenderer& RegfxVulkanRenderingContextX11::renderer() {
    return mFrame->renderer();
}

IRendererBackend& RegfxVulkanRenderingContextX11::backend() {
    return mFrame->backend();
}

ACanvas& RegfxVulkanRenderingContextX11::canvas() {
    return mFrame->canvas();
}

int RegfxVulkanRenderingContextX11::swapInterval() const {
    return mPresenter->vsync() ? 1 : 0;
}

void RegfxVulkanRenderingContextX11::setSwapInterval(int interval) {
    mPresenter->setVsync(interval > 0);
}

RegfxVulkanRenderingContextX11::~RegfxVulkanRenderingContextX11() {
    // the frame renderer uses the device; the presenter owns the swapchain
    mFrame.reset();
    mPresenter.reset();
}

void RegfxVulkanRenderingContextX11::init(const Init& init) {
    PlatformAbstractionX11::ensureXLibInitialized();

    // Vulkan doesn't need a special visual: the default one
    static XVisualInfo* vi = nullptr;
    static XSetWindowAttributes swa;
    if (!vi) {
        XVisualInfo viTemplate;
        aui::zero(viTemplate);
        auto screen = DefaultScreen(PlatformAbstractionX11::ourDisplay);
        viTemplate.visualid = DefaultVisual(PlatformAbstractionX11::ourDisplay, screen)->visualid;
        viTemplate.c_class = TrueColor;
        int count;
        vi = XGetVisualInfo(PlatformAbstractionX11::ourDisplay, VisualIDMask | VisualClassMask, &viTemplate, &count);
        if (!vi) {
            throw AException("unable to pick visual info");
        }
        swa.colormap = XCreateColormap(
            PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::ourScreen->root, vi->visual, AllocNone);
        swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                         StructureNotifyMask | PointerMotionMask | PropertyChangeMask | FocusChangeMask;
    }
    xInitNativeWindow(init, swa, vi);

    const auto visualId = vi->visualid;
    Display* display = PlatformAbstractionX11::ourDisplay;
    Window handle = PlatformAbstractionX11::nativeHandle(init.window);

    RegfxVulkanSurfaceFactory factory;
    factory.instanceExtensions = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME };
    factory.createSurface = [=](VkInstance instance, PFN_vkGetInstanceProcAddr proc) -> VkSurfaceKHR {
        auto create = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(proc(instance, "vkCreateXlibSurfaceKHR"));
        if (!create) {
            return VK_NULL_HANDLE;
        }
        VkXlibSurfaceCreateInfoKHR info { VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR };
        info.dpy = display;
        info.window = handle;
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (create(instance, &info, nullptr, &surface) != VK_SUCCESS) {
            return VK_NULL_HANDLE;
        }
        return surface;
    };
    factory.supportsPresentation = [=](VkInstance instance, VkPhysicalDevice device, uint32_t family,
                                       PFN_vkGetInstanceProcAddr proc) {
        auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceXlibPresentationSupportKHR>(
            proc(instance, "vkGetPhysicalDeviceXlibPresentationSupportKHR"));
        return query && query(device, family, display, visualId) == VK_TRUE;
    };

    mPresenter = RegfxVulkanPresenter::make(factory);
    mFrame = std::make_unique<RegfxFrameRenderer>(mPresenter->runtime());
    aui::logger().info("RegfxVulkan") << "regfx (Vulkan) is ready";
}

void RegfxVulkanRenderingContextX11::destroyNativeWindow(ASurface& window) {
    mFrame.reset();
    mPresenter.reset();
    xDestroyNativeWindow(window);
}

void RegfxVulkanRenderingContextX11::beginPaint(ASurface& window) {
    CommonRenderingContext::beginPaint(window);
    mFrame->begin(window.getSize());
}

void RegfxVulkanRenderingContextX11::endPaint(ASurface& window) {
    auto target = mPresenter->acquire(window.getSize());
    mFrame->end(target);
    if (target) {
        mPresenter->present();
    }
    CommonRenderingContext::endPaint(window);
}

AImage RegfxVulkanRenderingContextX11::makeScreenshot() {
    return mFrame->screenshot();
}
