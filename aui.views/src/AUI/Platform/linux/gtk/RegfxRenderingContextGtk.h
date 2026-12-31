/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <AUI/Platform/CommonRenderingContext.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <AUI/Common/SharedPtr.h>
#include "RenderingContextGtk.h"
#include "GtkGLSurface.h"

class RegfxFrameRenderer;
class RegfxGLPresenter;

/**
 * @brief regfx under GTK. GTK takes frames as textures of its GL context, so regfx draws with OpenGL or OpenGL ES here.
 */
class RegfxRenderingContextGtk : public CommonRenderingContext, public RenderingContextGtk {
public:
    /**
     * @param api AUTO (whatever GDK prefers), OPENGL or OPENGL_ES
     * @throws AException for other APIs
     */
    RegfxRenderingContextGtk(ARenderingContextOptions::Regfx::Api api, ASurface& window);
    ~RegfxRenderingContextGtk() override;

    void init(const Init& init) override {}
    void destroyNativeWindow(ASurface& window) override;

    void beginPaint(ASurface& window) override;
    void endPaint(ASurface& window) override;
    void beginResize(ASurface& window) override {}
    void endResize(ASurface& window) override {}

    void gtkRealize(aui::gtk4_fake::GtkWidget* widget) override;
    void gtkSnapshot(aui::gtk4_fake::GtkWidget* widget, aui::gtk4_fake::GtkSnapshot* snapshot) override;
    void gtkUnrealize(aui::gtk4_fake::GtkWidget* widget) override;
    void gtkDoUnderContext(const std::function<void()>& callback) override;

    AImage makeScreenshot() override;

    [[nodiscard]]
    AString rendererName() const override;

    IRenderer& renderer() override;
    IRendererBackend& backend() override;
    ACanvas& canvas() override;

private:
    ARenderingContextOptions::Regfx::Api mApi;
    GtkGLSurface mSurface;
    unsigned mFramebuffer = 0;   // of the frame being drawn
    _unique<RegfxGLPresenter> mPresenter;
    _unique<RegfxFrameRenderer> mFrame;
};
