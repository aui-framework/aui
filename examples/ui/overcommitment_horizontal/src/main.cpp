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

#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>

using namespace aui;
using namespace ass;

static _<AView> root() {
    return Vertical { .modifier = Modifier {} | FixedSize { 100_dp } | Border { 1_px, AColor::GRAY } } += {
        Horizontal { .modifier = Border { 1_px, AColor::RED } } +=
        {
            Button {} +=
            {
                Label { .text = "Visible" },
            },
            Button {} +=
            {
                Label { .text = "Overlaps with border" },
            },
        },
        Button {} +=
        {
            Label { .text = "OK" },
        },
    };
}

AUI_ENTRY {
    auto window = _new<AWindow>();
    window->setContents(
        Centered {} += {
            root(),
        });
    window->show();
    return 0;
}
