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
#include "AUI/View/ASlider.h"

using namespace ass;
using namespace aui;

struct State {
    AProperty<float> degrees = 120;   // 0-360
};

// This example shows two ways of defining custom views: through function or through struct

_<AView> sliderMinMax(
    contract::In<float> value, std::function<void(float)> onValueChanged, contract::In<float> min = 0.f,
    contract::In<float> max = 100.f) {
    return Slider {
        .value = AUI_REACT((*value - *min) / (*max - *min)),
        .onValueChanged =
            [onValueChanged = std::move(onValueChanged), min, max](float value) {
                onValueChanged(glm::mix(*min, *max, value));
            }
    };
}

struct SliderMinMax {
    contract::In<Modifier> modifier;
    contract::In<float> value;
    std::function<void(float)> onValueChanged;
    contract::In<float> min = 0.f;
    contract::In<float> max = 100.f;

    static _<AView> render(SliderMinMax p) {
        auto value = std::move(p.value);
        auto min = std::move(p.min);
        auto max = std::move(p.max);
        return Slider {
            .modifier = std::move(p.modifier),
            .value = AUI_REACT((*value - *min) / (*max - *min)),
            .onValueChanged =
                [onValueChanged = std::move(p.onValueChanged), min, max](float value) {
                    onValueChanged(glm::mix(*min, *max, value));
                }
        };
    }
};

AUI_ENTRY {
    auto window = _new<AWindow>("Two sliders, one value", 300_dp, 150_dp);
    auto state = _new<State>();
    aui::setContent(*window, Vertical { .modifier = Modifier {} | Padding { 16_dp } | LayoutSpacing { 12_dp } } += {
                                 Label { .text = "Function" },
                                 sliderMinMax(
                                     AUI_REACT(state->degrees), [state](float v) { state->degrees = v; }, 0.f, 360.f),
                                 Label { .text = "Component" },
                                 SliderMinMax {
                                     .value = AUI_REACT(state->degrees),
                                     .onValueChanged = [state](float v) { state->degrees = v; },
                                     .min = 0.f,
                                     .max = 360.f,
                                 },
                                 Label { .text = AUI_REACT("Value: {}°"_format(int(state->degrees))) },
                             });
    window->show();
    return 0;
}
