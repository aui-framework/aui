// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <AUI/Render/ABrush.h>
#include <AUI/Util/AAngleRadians.h>
#include <AUI/ASS/Property/BackgroundGradient.h>
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/ASS/Property/Border.h>
#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/Margin.h>
#include <AUI/View/AGroupBox.h>
#include <AUI/View/ASlider.h>

namespace aui::color_picker {

/**
 * @brief A view showing a solid color from a reactive input.
 *
 * Copy this component to use your own UI kit's presentation.
 *
 * <!-- aui:component aui.views/src/AUI/View/AColorPicker.h ColorView_component -->
 * @ingroup views_indication
 *
 * <!-- aui:snippet examples/ui/color_picker1/src/main.cpp colorpicker_example -->
 */
/// [ColorView_component]
struct ColorView {
    ModifierArg modifier;
    contract::In<AColor> color = AColor::BLACK;

    static _<AView> render(ColorView p) {
        auto swatch = _new<AView>();
        auto color = std::move(p.color);
        ModifierArg fill = AUI_REACT(Modifier {} | ass::BackgroundSolidV2 { *color } | ass::Expanding {});
        std::move(fill).bindTo(AUI_SLOT(swatch)::setModifier);
        return Centered { .modifier = std::move(p.modifier) } += {
            std::move(swatch),
        };
    }
};
/// [ColorView_component]

/**
 * @brief Three sliders for editing the channels of a color.
 *
 * Copy this component to use your own UI kit's presentation.
 *
 * <!-- aui:component aui.views/src/AUI/View/AColorPicker.h SlidersRGB_component -->
 * @ingroup views_input
 *
 * <!-- aui:snippet examples/ui/color_picker1/src/main.cpp colorpicker_example -->
 */
/// [SlidersRGB_component]
struct SlidersRGB {
    using Channel = float AColor::*;

    ModifierArg modifier;
    contract::In<AColor> color = AColor::BLACK;
    std::function<void(AColor)> onColorChanged;

    static _<AViewContainer> render(SlidersRGB p) {
        auto sliders = Vertical {} += {
            channelSlider(p.color, p.onColorChanged, &AColor::r),
            channelSlider(p.color, p.onColorChanged, &AColor::g),
            channelSlider(std::move(p.color), std::move(p.onColorChanged), &AColor::b),
        };
        sliders->getLayout()->setSpacing(4_dp);
        std::move(p.modifier).bindTo(AUI_SLOT(sliders)::setModifier);
        return sliders;
    }

private:
    static _<AView>
    channelSlider(contract::In<AColor> color, std::function<void(AColor)> onColorChanged, Channel channel) {
        auto track = _new<AView>();
        ModifierArg trackStyle = AUI_REACT(
            Modifier {} | ass::Expanding {} |
            ass::BackgroundGradient {
              adjustChannel(*color, channel, 0.f),
              adjustChannel(*color, channel, 1.f),
              90_deg,
            } |
            ass::MinSize { 20_dp });
        std::move(trackStyle).bindTo(AUI_SLOT(track)::setModifier);

        auto handle = _new<AView>();
        handle->setModifier(
            Modifier {} | ass::FixedSize { 3_px, {} } | ass::Expanding {} | ass::BackgroundSolidV2 { AColor::WHITE } |
            ass::Border { 1_px, AColor::BLACK } | ass::Margin { 4_px, 0 });

        return makeSlider(
            AUI_REACT(std::invoke(channel, *color)),
            [color, onColorChanged = std::move(onColorChanged), channel](float_within_0_1 value) {
                if (onColorChanged) {
                    onColorChanged(adjustChannel(*color, channel, value));
                }
            },
            std::move(track), std::move(handle));
    }

    static AColor adjustChannel(AColor src, Channel channel, float value) {
        std::invoke(channel, src) = value;
        return src;
    }
};
/// [SlidersRGB_component]
}   // namespace aui::color_picker

namespace declarative::color_picker {
using aui::color_picker::ColorView;
using aui::color_picker::SlidersRGB;
}   // namespace declarative::color_picker
