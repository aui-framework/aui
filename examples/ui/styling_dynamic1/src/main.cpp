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

/// [ACheckBox_example]
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/ACheckBox.h>

using namespace aui;
using namespace ass;

struct State {
    AProperty<bool> checked = false;
};

_<AView> minimalCheckBox(contract::In<bool> checked, std::function<void(bool)> onCheckedChange) {
    return CheckBox { .checked = std::move(checked), .onCheckedChange = std::move(onCheckedChange) } += {
        Label { .text = "Green" },
    };
}

AUI_ENTRY {
    auto window = _new<AWindow>("Text color", 260_dp, 84_dp);
    auto state = _new<State>();
    aui::setContent(*window, Vertical { .modifier = Modifier {} | Padding { 16_dp } | LayoutSpacing { 12_dp } } += {
                                 minimalCheckBox(AUI_REACT(state->checked), [=](bool checked) { state->checked = checked; }),
                                 Label { .modifier = AUI_REACT(Modifier {} | TextColor { state->checked ? AColor::GREEN : AColor::RED }),
                                         .text = "This text follows the checkbox." },
                             });
    window->show();
    return 0;
}

/// [ACheckBox_example]
