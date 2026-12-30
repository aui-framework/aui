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

/// [gradient_example]
#include "AUI/View/AColorPicker.h"
#include "AUI/View/AGroupBox.h"

#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/ALabel.h>

using namespace aui;
using namespace ass;

struct State {
    AProperty<AColor> colorTop = AColor::RED;
    AProperty<AColor> colorBottom = AColor::BLUE;
};

/// [compose_modifiers]
static Modifier gradient(AColor top, AColor bottom) {
    return BackgroundGradient { top, bottom, 180_deg };
}

static Modifier preview(AColor top, AColor bottom) {
    static const auto frame = Modifier {} | MinSize { 100_dp, 100_dp } | Expanding {};
    return frame | gradient(top, bottom);
}
/// [compose_modifiers]

struct TitledColorPicker {
    contract::In<Modifier> modifier;
    contract::In<AString> title = "Color picker";
    contract::In<AColor> color;
    std::function<void(AColor)> onColorChanged;

    static _<AView> render(TitledColorPicker p) {
        auto heading = Horizontal {} += {
            color_picker::ColorView { .color = p.color },
            Label { .text = std::move(p.title) },
        };
        return GroupBox { .modifier = std::move(p.modifier), .title = std::move(heading) } += {
            color_picker::SlidersRGB {
              .color = std::move(p.color),
              .onColorChanged = std::move(p.onColorChanged),
            },
        };
    }
};

AUI_ENTRY {
    auto window = _new<AWindow>("Gradient Builder", 300_dp, 100_dp);
    auto state = _new<State>();
    window->setContents(
        Horizontal {} += {
          View { .modifier = AUI_REACT(preview(*state->colorTop, *state->colorBottom)) },
          Vertical {} += {
            TitledColorPicker {
              .title = "Top",
              .color = AUI_REACT(state->colorTop),
              .onColorChanged = [state](AColor color) { state->colorTop = color; },
            },
            TitledColorPicker {
              .title = "Bottom",
              .color = AUI_REACT(state->colorBottom),
              .onColorChanged = [state](AColor color) { state->colorBottom = color; },
            },
          },
        });
    window->show();
    return 0;
}

/// [gradient_example]
