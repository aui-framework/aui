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
#include "RenderingContextX11.h"
#include <AUI/Common/SharedPtr.h>

// regfx headers must not be included here: X11 headers define macros (None, Always) that break them.
class RegfxFrameRenderer;
class RegfxGLPresenter;

/**
 * @brief regfx over OpenGL or OpenGL ES (GLX) in an X11 window.
 */
class RegfxGLRenderingContextX11 : public CommonRenderingContext, public RenderingContextX11 {
public:
    explicit RegfxGLRenderingContextX11(bool es);
    ~RegfxGLRenderingContextX11() override;

    void init(const Init& init) override;
    void destroyNativeWindow(ASurface& window) override;

    void beginPaint(ASurface& window) override;
    void endPaint(ASurface& window) override;
    void beginResize(ASurface& window) override;
    void endResize(ASurface& window) override {}

    AImage makeScreenshot() override;

    [[nodiscard]] AString rendererName() const override {
        return mEs ? "regfx / OpenGL ES" : "regfx / OpenGL";
    }

    IRenderer& renderer() override;
    IRendererBackend& backend() override;
    ACanvas& canvas() override;

    bool isVsyncSupported() const noexcept override;
    int swapInterval() const override;
    void setSwapInterval(int interval) override;

private:
    bool mEs;
    unsigned long mGlxWindow = 0;
    int mSwapInterval = 1;
    _unique<RegfxGLPresenter> mPresenter;
    _unique<RegfxFrameRenderer> mFrame;

    void makeCurrent();
};
