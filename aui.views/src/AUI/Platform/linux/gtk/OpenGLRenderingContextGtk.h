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

#include "RenderingContextGtk.h"
#include <AUI/Platform/OpenGLRenderingContext.h>
#include "GtkGLSurface.h"

class OpenGLRenderingContextGtk: public OpenGLRenderingContext, public RenderingContextGtk {
public:
    OpenGLRenderingContextGtk(const ARenderingContextOptions::OpenGL& config, ASurface& window)
      : OpenGLRenderingContext(config), RenderingContextGtk(window) {}

    ~OpenGLRenderingContextGtk() override = default;
    void init(const Init& init) override;
    void destroyNativeWindow(ASurface& window) override;
    void gtkRealize(aui::gtk4_fake::GtkWidget* widget) override;
    void gtkSnapshot(aui::gtk4_fake::GtkWidget* widget, aui::gtk4_fake::GtkSnapshot* snapshot) override;
    void gtkUnrealize(aui::gtk4_fake::GtkWidget* widget) override;
    void beginResize(ASurface& window) override;
    void endResize(ASurface& window) override;

    void gtkDoUnderContext(const std::function<void()>& callback) override; // this is soo bad

private:
    GtkGLSurface mSurface;
};
