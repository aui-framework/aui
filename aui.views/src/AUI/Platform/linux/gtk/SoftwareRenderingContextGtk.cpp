// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "SoftwareRenderingContextGtk.h"

#include <cmath>
#include "GtkGLSurface.h"
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/linux/IPlatformAbstraction.h>

using namespace aui::gtk4_fake;

void SoftwareRenderingContextGtk::destroyNativeWindow(ASurface& window) {
    GtkGLSurface::destroyNativeWindow(window);
}

void SoftwareRenderingContextGtk::gtkSnapshot(GtkWidget* widget, GtkSnapshot* snapshot) {
    const auto scale = float(gdk_surface_get_scale(gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(widget)))));
    const glm::uvec2 size { std::ceil(gtk_widget_get_width(widget) * scale),
                            std::ceil(gtk_widget_get_height(widget) * scale) };
    if (size.x == 0 || size.y == 0) {
        return;
    }
    if (size != mBitmapSize || !mBitmapBlob) {
        mBitmapSize = size;
        reallocate();
        mWindow.onResize(int(size.x), int(size.y));
    }

    IPlatformAbstraction::setCurrentWindow(&mWindow);
    AWindow::getWindowManager().watchdog().runOperation([&] {
        if (auto w = dynamic_cast<AWindow*>(&mWindow)) {
            IPlatformAbstraction::redrawFlag(*w) = false;
        }
        mWindow.redraw();
    });

    auto bytes = g_bytes_new(mBitmapBlob, std::size_t(size.x) * size.y * 4);
    auto texture = gdk_memory_texture_new(int(size.x), int(size.y), GDK_MEMORY_B8G8R8A8_PREMULTIPLIED, bytes,
                                          std::size_t(size.x) * 4);
    g_bytes_unref(bytes);

    gtk_snapshot_save(snapshot);
    gtk_snapshot_scale(snapshot, 1.f / scale, 1.f / scale);
    const graphene_rect_t rect {
        .origin = { 0.f, 0.f },
        .size = { float(size.x), float(size.y) },
    };
    gtk_snapshot_append_scaled_texture(snapshot, texture, GSK_SCALING_FILTER_NEAREST, &rect);
    gtk_snapshot_restore(snapshot);
    g_object_unref(texture);
}
