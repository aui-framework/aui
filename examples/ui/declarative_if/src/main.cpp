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

#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/ACheckBox.h>

using namespace ass;
using namespace aui;

struct State {
    AProperty<bool> showSpoiler = false;
};

AUI_ENTRY {
    auto window = _new<AWindow>("Reactive visibility", 260_dp, 84_dp);
    auto state = _new<State>();
    aui::setContent(*window, Vertical { .modifier = Modifier {} | Padding { 16_dp } | LayoutSpacing { 12_dp } } += {
                                 CheckBox {
                                     .checked = AUI_REACT(state->showSpoiler),
                                     .onCheckedChange = [state](bool checked) { state->showSpoiler = checked; },
                                 } += {
                                     Label { .text = "Show spoiler" },
                                 },
                                 Label {
                                     .modifier = AUI_REACT(Modifier {} | (state->showSpoiler ? Visibility::VISIBLE : Visibility::GONE)),
                                     .text = "The butler did it.",
                                 },
                             });
    window->show();
    return 0;
}
