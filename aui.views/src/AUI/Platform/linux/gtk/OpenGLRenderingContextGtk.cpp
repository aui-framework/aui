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

//
// Created by alex2772 on 5/2/25.
//

#include "OpenGLRenderingContextGtk.h"

#include <AUI/Platform/linux/IPlatformAbstraction.h>
#include "PlatformAbstractionGtk.h"
#include "gtk_functions.h"

using namespace aui::gtk4_fake;

void OpenGLRenderingContextGtk::init(const IRenderingContext::Init& init) {
}

void OpenGLRenderingContextGtk::destroyNativeWindow(ASurface& window) {
    GtkGLSurface::destroyNativeWindow(window);
}

void OpenGLRenderingContextGtk::gtkRealize(GtkWidget* widget) {
    GtkGLSurface::createContext(widget, static_cast<GdkGLAPI>(GDK_GL_API_GL | GDK_GL_API_GLES));

    if (!OpenGLBackend::loadGL(GtkGLSurface::getProcAddress, GtkGLSurface::isES())) {
        throw AException("Failed to load GL");
    }

    auto acquired = GtkGLSurface::contextScope();

    mRenderer = ourRenderer();
    mCanvas = std::make_unique<ADisplayListCanvas>(mDrawList, *mRenderer);
    mRendererWrapper = std::make_unique<AUIRenderer>(*mCanvas, *mRenderer);
    mFlipY = true;
}

void OpenGLRenderingContextGtk::gtkSnapshot(GtkWidget* widget, GtkSnapshot* snapshot) {
    if (!GtkGLSurface::hasContext()) {
        return;
    }
    auto acquired = GtkGLSurface::contextScope();
    mSurface.snapshot(widget, snapshot, mWindow, [&](unsigned framebuffer) {
        IPlatformAbstraction::setCurrentWindow(&mWindow);

        gl::Framebuffer::DEFAULT_FB = framebuffer;
        AWindow::getWindowManager().watchdog().runOperation([&] {
            if (auto w = dynamic_cast<AWindow*>(&mWindow)) {
                IPlatformAbstraction::redrawFlag(*w) = false;
            }
            mWindow.redraw();
        });
    });
}

void OpenGLRenderingContextGtk::gtkUnrealize(GtkWidget* widget) {
    mSurface.unrealize();
}

void OpenGLRenderingContextGtk::beginResize(ASurface& window) {

}
void OpenGLRenderingContextGtk::endResize(ASurface& window) {

}

void OpenGLRenderingContextGtk::gtkDoUnderContext(const std::function<void()>& callback) {
    auto scope = GtkGLSurface::contextScope();
    RenderingContextGtk::gtkDoUnderContext(callback);
}
