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


#pragma once

#include <functional>
#include <vector>
#include <glm/glm.hpp>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Render/Regfx/RegfxRuntime.h>

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>

/**
 * @brief Describes how a window system creates Vulkan surfaces. Implemented by the platform code.
 */
struct RegfxVulkanSurfaceFactory {
    /**
     * @brief Instance extensions to enable (i.e., VK_KHR_surface and VK_KHR_xlib_surface).
     */
    std::vector<const char*> instanceExtensions;

    /**
     * @brief Creates a surface of the window.
     */
    std::function<VkSurfaceKHR(VkInstance, PFN_vkGetInstanceProcAddr)> createSurface;

    /**
     * @brief Whether presentation from the queue family is possible. Optional.
     */
    std::function<bool(VkInstance, VkPhysicalDevice, uint32_t family, PFN_vkGetInstanceProcAddr)> supportsPresentation;
};

/**
 * @brief Vulkan device shared by windows (see RegfxRuntime) and swapchain of a window.
 */
class RegfxVulkanPresenter {
public:
    /**
     * @param factory how to create the surface of the window
     * @throws AException if Vulkan is unavailable
     */
    static _unique<RegfxVulkanPresenter> make(const RegfxVulkanSurfaceFactory& factory);

    ~RegfxVulkanPresenter();

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @brief Acquires the next image of the swapchain; recreates the swapchain if needed.
     * @param size size of the window in pixels
     * @return the image to draw to; null if the window can't be drawn right now
     */
    regfx::Arc<regfx::Texture> acquire(glm::uvec2 size);

    /**
     * @brief Presents the image acquired by acquire().
     */
    void present();

    void setVsync(bool enabled);

    [[nodiscard]]
    bool vsync() const noexcept {
        return mVsync;
    }

    struct Impl;

private:
    explicit RegfxVulkanPresenter(_unique<Impl> impl, _<RegfxRuntime> runtime);

    _unique<Impl> mImpl;
    _<RegfxRuntime> mRuntime;
    bool mVsync = true;
};
