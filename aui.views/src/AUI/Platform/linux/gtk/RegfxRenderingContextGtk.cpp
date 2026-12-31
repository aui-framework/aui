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

// gio goes before AUI headers: their `signals` macro breaks it
#include "gtk_types.h"
#include <AUI/Render/Regfx/RegfxFrameRenderer.h>
#include <AUI/Platform/Regfx/RegfxGL.h>
#include "RegfxRenderingContextGtk.h"

#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/linux/IPlatformAbstraction.h>
#include <AUI/Logging/ALogger.h>

using namespace aui::gtk4_fake;
using Api = ARenderingContextOptions::Regfx::Api;

namespace {
void requestLayoutRecursively(AView& view) {
    if (auto container = dynamic_cast<AViewContainerBase*>(&view)) {
        for (const auto& child : container->getViews()) {
            requestLayoutRecursively(*child);
        }
    }
    view.requestLayout();
}
}   // namespace

RegfxRenderingContextGtk::RegfxRenderingContextGtk(Api api, ASurface& window)
  : RenderingContextGtk(window), mApi(api) {
    if (api != Api::AUTO && api != Api::OPENGL && api != Api::OPENGL_ES) {
        throw AException("regfx: GTK takes OpenGL and OpenGL ES frames only");
    }
}

RegfxRenderingContextGtk::~RegfxRenderingContextGtk() {
    auto scope = GtkGLSurface::contextScope();
    mFrame.reset();
    mPresenter.reset();
}

AString RegfxRenderingContextGtk::rendererName() const {
    if (mApi == Api::AUTO) {
        // GDK chooses between OpenGL and OpenGL ES when the window is realized, which is logged then
        return "regfx (GTK)";
    }
    return mApi == Api::OPENGL_ES ? "regfx / OpenGL ES (GTK)" : "regfx / OpenGL (GTK)";
}

IRenderer& RegfxRenderingContextGtk::renderer() { return mFrame->renderer(); }

IRendererBackend& RegfxRenderingContextGtk::backend() { return mFrame->backend(); }

ACanvas& RegfxRenderingContextGtk::canvas() { return mFrame->canvas(); }

void RegfxRenderingContextGtk::gtkRealize(GtkWidget* widget) {
    const int apis = mApi == Api::OPENGL      ? GDK_GL_API_GL
                     : mApi == Api::OPENGL_ES ? GDK_GL_API_GLES
                                              : GDK_GL_API_GL | GDK_GL_API_GLES;
    GtkGLSurface::createContext(widget, static_cast<GdkGLAPI>(apis));
    if (!GtkGLSurface::hasContext()) {
        throw AException("regfx: GDK has no GL context");
    }
    auto scope = GtkGLSurface::contextScope();
    if (mFrame) {
        return;
    }
    mPresenter = RegfxGLPresenter::make(GtkGLSurface::getProcAddress, [] {
        return std::shared_ptr<void>(GtkGLSurface::contextScope());
    });
    mFrame = std::make_unique<RegfxFrameRenderer>(mPresenter->runtime());
    // GTK creates the GL context when the window is realized, so views may have been measured before regfx took over
    // text measurement
    requestLayoutRecursively(mWindow);
    aui::logger().info("RegfxGtk") << "regfx (" << (mPresenter->isES() ? "OpenGL ES" : "OpenGL") << ") is ready";
}

void RegfxRenderingContextGtk::gtkSnapshot(GtkWidget* widget, GtkSnapshot* snapshot) {
    if (!mFrame) {
        return;
    }
    auto scope = GtkGLSurface::contextScope();
    mSurface.snapshot(widget, snapshot, mWindow, [&](unsigned framebuffer) {
        IPlatformAbstraction::setCurrentWindow(&mWindow);
        mFramebuffer = framebuffer;
        AWindow::getWindowManager().watchdog().runOperation([&] {
            if (auto w = dynamic_cast<AWindow*>(&mWindow)) {
                IPlatformAbstraction::redrawFlag(*w) = false;
            }
            mWindow.redraw();
        });
    });
}

void RegfxRenderingContextGtk::beginPaint(ASurface& window) {
    CommonRenderingContext::beginPaint(window);
    mFrame->begin(window.getSize());
}

void RegfxRenderingContextGtk::endPaint(ASurface& window) {
    // unlike the default framebuffer, the first row of the texture is the top one for GTK
    mFrame->end(mPresenter->acquire(window.getSize(), mFramebuffer), false);
    CommonRenderingContext::endPaint(window);
}

void RegfxRenderingContextGtk::gtkUnrealize(GtkWidget* widget) {
    auto scope = GtkGLSurface::contextScope();
    mSurface.unrealize();
}

void RegfxRenderingContextGtk::gtkDoUnderContext(const std::function<void()>& callback) {
    auto scope = GtkGLSurface::contextScope();
    RenderingContextGtk::gtkDoUnderContext(callback);
}

void RegfxRenderingContextGtk::destroyNativeWindow(ASurface& window) {
    {
        auto scope = GtkGLSurface::contextScope();
        mFrame.reset();
        mPresenter.reset();
    }
    GtkGLSurface::destroyNativeWindow(window);
}

AImage RegfxRenderingContextGtk::makeScreenshot() {
    if (!mFrame) {
        return {};
    }
    auto scope = GtkGLSurface::contextScope();
    return mFrame->screenshot();
}
