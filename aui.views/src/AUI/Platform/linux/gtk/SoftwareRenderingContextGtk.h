// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

// gio goes before AUI headers: their `signals` macro breaks it
#include "gtk_types.h"
#include "RenderingContextGtk.h"
#include <AUI/Platform/SoftwareRenderingContext.h>

/**
 * @brief The software rasterizer under GTK: frames are handed over as memory textures.
 */
class SoftwareRenderingContextGtk : public SoftwareRenderingContext, public RenderingContextGtk {
public:
    explicit SoftwareRenderingContextGtk(ASurface& window) : RenderingContextGtk(window) {}

    void destroyNativeWindow(ASurface& window) override;

    void gtkRealize(aui::gtk4_fake::GtkWidget* widget) override {}
    void gtkSnapshot(aui::gtk4_fake::GtkWidget* widget, aui::gtk4_fake::GtkSnapshot* snapshot) override;
    void gtkUnrealize(aui::gtk4_fake::GtkWidget* widget) override {}
};
