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

#include "AUI/View/AButton.h"

#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include "AUI/View/AProgressBar.h"
#include "AUI/View/ASlider.h"

using namespace ass;
using namespace aui;

struct State {
    AProperty<float> degrees = 0;   // 0-360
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
    ModifierArg modifier;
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
    auto window = _new<AWindow>("ui_struct_or_func", 300_dp, 100_dp);
    auto state = _new<State>();
    window->setContents(
        Vertical {} += {
          sliderMinMax(
              AUI_REACT(state->degrees), [state](float v) { state->degrees = v; }, 0.f, 360.f),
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
