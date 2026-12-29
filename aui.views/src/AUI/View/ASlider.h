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

#include "AViewContainer.h"
#include "AProgressBar.h"
#include <AUI/ASS/AStylesheet.h>
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/ASS/Property/BorderRadius.h>
#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/MinSize.h>

namespace declarative {

/**
 * @brief Slider control.
 * ![](imgs/views/ASlider.png)
 * @details
 *
 * The `Slider` represents a horizontal slider control that can be
 * used in declarative UI definitions. It exposes a single value in the
 * range from zero to one and emits a signal whenever the value changes. The visual
 * representation consists of a *track* and a *handle* view. By default the
 * track and handle are ordinary views composed by the component's `render` function.
 *
 * The `aui::Slider` component calls `onValueChanged` as the user drags the handle.
 *
 * ## Build a slider for your UI kit
 *
 * Copy the component to change its track or handle. It wires the two views to the reusable input behavior
 * through `aui::makeSlider`. Its callback should update the application property that supplies `value`.
 *
 * <!-- aui:component aui.views/src/AUI/View/ASlider.h Slider_component -->
 *
 * @ingroup views_input
 */
struct API_AUI_VIEWS Slider {
    /**
     * @brief Current slider value in the range from zero to one.
     * @details
     * The value is a contract input, meaning it can be bound to other
     * components or data models. Changing this value programmatically will
     * update the handle position.
     */
    contract::In<aui::float_within_0_1> value;

    /**
     * @brief Slot that is called whenever the slider value changes.
     * @details
     * The slot receives the new value as a `float_within_0_1`. The
     * implementation expects the consumer to update the `value`
     * contract inside this slot.
     */
    std::function<void(aui::float_within_0_1)> onValueChanged;

    /**
     * @brief View representing the slider track.
     * @details
     * By default this is created by `defaultTrack(value)` which creates a
     * simple rectangular track. Users can replace this with a custom view
     * to change the appearance.
     */
    _<AView> track = defaultTrack(value);

    /**
     * @brief View representing the slider handle.
     * @details
     * The default implementation is provided by `defaultHandle()`.
     */
    _<AView> handle = defaultHandle();

    /**
     * @brief Creates a default track view.
     * @param value The slider value contract.
     * @return A view representing the track.
     * @details
     * The returned view is a simple rectangle that visually represents
     * the slider's range. It listens to the `value` contract to update its
     * visual state.
     *
     * <!-- aui:snippet aui.views/src/AUI/View/ASlider.h defaultTrack -->
     *
     */
    static _<AView> defaultTrack(const contract::In<aui::float_within_0_1>& value);

    /**
     * @brief Creates a default handle view.
     * @return A view representing the handle.
     * @details
     * The handle is a draggable element that the user can move along the
     * track. It updates the `value` contract when dragged.
     *
     * <!-- aui:snippet aui.views/src/AUI/View/ASlider.h defaultHandle -->
     */
    static _<AView> defaultHandle();

    _<AView> operator()();
};
}   // namespace declarative

namespace aui {
/**
 * @brief Combine a user-drawn track and handle with the slider's input behavior.
 *
 * The track should observe the same value contract to reflect the handle's position.
 */
API_AUI_VIEWS _<AViewContainer> makeSlider(
    contract::In<float_within_0_1> value, std::function<void(float_within_0_1)> onValueChanged, _<AView> track,
    _<AView> handle);

/**
 * @brief A horizontal slider with a value between zero and one.
 */
/// [Slider_component]
struct Slider {
    ModifierArg modifier;
    contract::In<float_within_0_1> value = 0.f;
    std::function<void(float_within_0_1)> onValueChanged;

    /// [defaultTrack]
    static _<AView> defaultTrack(const contract::In<float_within_0_1>& value) {
        return ProgressBar {
            .modifier =
                Modifier {} | ass::Expanding { 1, 0 } | ass::FixedSize { {}, 4_dp } | ass::MinSize { 150_dp, {} },
            .progress = value,
        };
    }
    /// [defaultTrack]

    /// [defaultHandle]
    static _<AView> defaultHandle() {
        auto handle = _new<AView>();
        handle->setModifier(
            Modifier {} | ass::BackgroundSolidV2 { AStylesheet::getOsThemeColor() } | ass::FixedSize { 8_dp } |
            ass::BorderRadius { 4_dp });
        return handle;
    }
    /// [defaultHandle]

    static _<AViewContainer> render(Slider p) {
        auto track = defaultTrack(p.value);
        auto view = makeSlider(std::move(p.value), std::move(p.onValueChanged), std::move(track), defaultHandle());
        std::move(p.modifier).bindTo(AUI_SLOT(view)::setModifier);
        return view;
    }
};
/// [Slider_component]
}   // namespace aui
