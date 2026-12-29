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

/// [AButton_enabled_example]
#include "AUI/Platform/AMessageBox.h"

#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ACheckBox.h>
#include <AUI/ASS/Property/Enabled.h>

using namespace aui;
using namespace ass;

struct State {
    AProperty<bool> buttonEnabled = true;
};

AUI_ENTRY {
    auto window = _new<AWindow>("Button state", 260_dp, 96_dp);
    auto state = _new<State>();

    aui::setContent(*window, Vertical { .modifier = Modifier {} | Padding { 16_dp } | LayoutSpacing { 12_dp } } += {
                                 CheckBox {
                                     .checked = AUI_REACT(state->buttonEnabled),
                                     .onCheckedChange = [state](bool checked) { state->buttonEnabled = checked; } } += {
                                     Label { .text = "Enable preview" },
                                 },
                                 Button { .modifier = AUI_REACT(Modifier {} | Enabled { state->buttonEnabled }), .onClick = [] {
                                             AMessageBox::show(dynamic_cast<AWindow*>(AWindow::current()), "Preview", "The button is enabled.");
                                         } } += {
                                     Label { .text = "Open preview" },
                                 },
                             });
    window->show();
    return 0;
}

/// [AButton_enabled_example]
