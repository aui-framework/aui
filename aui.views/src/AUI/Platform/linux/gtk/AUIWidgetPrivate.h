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

#include "AUIWidget.h"
#include "gtk_functions.h"

// What G_DECLARE_FINAL_TYPE (AUIWidget, aui_widget, AUI_WIDGET, WIDGET, GtkWidget) declares, except for g_autoptr
// support. The macro pastes unqualified GTK names, which would need `using namespace aui::gtk4_fake` in this header.
#define AUI_WIDGET_TYPE (aui_widget_get_type ())

GType aui_widget_get_type();

using AUIWidget = struct _AUIWidget;

struct AUIWidgetClass {
    aui::gtk4_fake::GtkWidgetClass parent_class;
};

inline AUIWidget* AUI_WIDGET_WIDGET(gpointer ptr) {
    return G_TYPE_CHECK_INSTANCE_CAST(ptr, aui_widget_get_type(), AUIWidget);
}

class GtkImeConnection;

struct _AUIWidget {
    aui::gtk4_fake::GtkWidget parent;
    RenderingContextGtk* renderingContext = nullptr;
    aui::gtk4_fake::GtkIMContext* imContext = nullptr; // legacy character-input context
    aui::gtk4_fake::GtkIMContext* activeImContext = nullptr;
    aui::gtk4_fake::GtkEventControllerKey* keyController = nullptr;
    bool nativeFocused = false;
    bool activeFocused = false;
    bool disposing = false;
    GtkImeConnection* imeServer = nullptr;
    // GtkEmojiChooser shared by the IME connections of this window. Parenting owns it; dispose unparents it.
    aui::gtk4_fake::GtkWidget* emojiChooser = nullptr;
    guint emojiChooserSource = 0;

    void focusActiveContext();
    void refreshImeScale();

    /**
     * @brief Returns the emoji chooser of this window, creating it if needed. Null while the window is disposing.
     */
    aui::gtk4_fake::GtkWidget* ensureEmojiChooser();

    /**
     * @brief Creates the emoji chooser and computes its size from idle callbacks, before the first request.
     * @details Mutter accepts a popup grab only until the next key event after the requesting key is released, e.g.
     * until Ctrl is released after ;. Creating and measuring a filled GtkEmojiChooser on demand takes long enough to
     * miss that on a slow machine; a prepared chooser is requested within a few milliseconds.
     */
    void prepareEmojiChooser();
};
