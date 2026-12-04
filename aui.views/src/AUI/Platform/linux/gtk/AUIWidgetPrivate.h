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

#include "AUIWidget.h"
#include "gtk_functions.h"

using namespace aui::gtk4_fake;

#define AUI_WIDGET_TYPE (aui_widget_get_type ())
G_DECLARE_FINAL_TYPE (AUIWidget, aui_widget, AUI_WIDGET, WIDGET, GtkWidget)

class GtkImeConnection;

struct _AUIWidget {
    GtkWidget parent;
    RenderingContextGtk* renderingContext = nullptr;
    GtkIMContext* imContext = nullptr; // legacy character-input context
    GtkIMContext* activeImContext = nullptr;
    GtkEventControllerKey* keyController = nullptr;
    bool nativeFocused = false;
    bool activeFocused = false;
    bool disposing = false;
    GtkImeConnection* imeServer = nullptr;

    void focusActiveContext();
    void refreshImeScale();
};
