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

#include <AUI/Platform/CommonRenderingContext.h>
#include <AUI/Common/SharedPtr.h>

class RegfxFrameRenderer;
class RegfxVulkanPresenter;
class RegfxD3D12Presenter;
class RegfxGLPresenter;

/**
 * @brief regfx in a Win32 window: Direct3D 12, Vulkan, OpenGL or OpenGL ES.
 * @note Not verified on hardware: written without access to Windows.
 */
class RegfxRenderingContextWin32 : public CommonRenderingContext {
public:
    explicit RegfxRenderingContextWin32(ARenderingContextOptions::Regfx::Api api);
    ~RegfxRenderingContextWin32() override;

    void init(const Init& init) override;
    void destroyNativeWindow(ASurface& window) override;

    void beginPaint(ASurface& window) override;
    void endPaint(ASurface& window) override;
    void beginResize(ASurface& window) override;
    void endResize(ASurface& window) override {}

    AImage makeScreenshot() override;

    [[nodiscard]] AString rendererName() const override;

    IRenderer& renderer() override;
    IRendererBackend& backend() override;
    ACanvas& canvas() override;

    bool isVsyncSupported() const noexcept override {
        return true;
    }
    int swapInterval() const override;
    void setSwapInterval(int interval) override;

private:
    ARenderingContextOptions::Regfx::Api mApi;
    int mSwapInterval = 1;
    bool mGlCurrent = false;
    _unique<RegfxVulkanPresenter> mVulkan;
    _unique<RegfxD3D12Presenter> mD3D12;
    _unique<RegfxGLPresenter> mGL;
    _unique<RegfxFrameRenderer> mFrame;

    void* mHwnd = nullptr;   // HWND

    void makeGlCurrent();

    /// Direct3D 12: replaces the lost device, the swapchain and the frame renderer with new ones.
    void recoverD3D12();
};
