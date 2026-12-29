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

#include <AUI/View/AView.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/Util/Declarative/Contracts.h>

/**
 * @brief Fixed-size view which is useful in UI building.
 * @ingroup views_arrangement
 * @details
 *
 * ASpacerFixed is fixed size blank view which acquires specified space in `Horizontal` and `Vertical` layouts. For the
 * rest of layout managers it does nothing.
 *
 * ASpacerFixed follows direction of its container layout. That is, for `Horizontal` layout it consumes horizontal space
 * only and for `Vertical` layout it consumes vertical space only.
 *
 * Example usage:
 * ```cpp
 * #include <AUI/View/ALabel.h>
 * #include <AUI/View/ASpacerFixed.h>
 *
 * using namespace aui;
 * auto row = Horizontal {} += {
 *     Label { .text = "Hello" },
 *     SpacerFixed { .space = 100_dp },
 *     Label { .text = "world" },
 * };
 * ```
 * In this case, SpacerFixed occupies `100_dp` of horizontal space.
 *
 * Copy the component to give your UI kit standard spacing values.
 *
 * <!-- aui:component aui.views/src/AUI/View/ASpacerFixed.h SpacerFixed_component -->
 */
class API_AUI_VIEWS ASpacerFixed : public AView {
public:
    explicit ASpacerFixed(AMetric space) : mSpace(space) {}

    /**
     * @brief Changes the space this view occupies.
     */
    void setSpace(AMetric space);

    [[nodiscard]]
    AMetric space() const noexcept { return mSpace; }

    bool consumesClick(const glm::ivec2& pos) override;
    DebugInspectorInfo debugInspectorInfo() override;

protected:
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;

private:
    AMetric mSpace;
};

namespace declarative {

/**
 * @declarativeformof{ASpacerFixed}
 */
struct SpacerFixed {
    /**
     * @brief Space to occupy along the direction of the parent layout.
     */
    contract::In<AMetric> space;

    _<ASpacerFixed> operator()();
};
}   // namespace declarative

namespace aui {
/**
 * @brief Blank space along the axis of the parent layout.
 * @details
 * The space can be [reactive](reactive.md).
 *
 * ```cpp
 * aui::SpacerFixed { .space = AUI_REACT(AMetric(height, AMetric::T_PX)) },
 * ```
 */
/// [SpacerFixed_component]
struct SpacerFixed {
    ModifierArg modifier;
    contract::In<AMetric> space = 0_dp;

    static _<ASpacerFixed> render(SpacerFixed p) {
        auto view = _new<ASpacerFixed>(0_dp);
        std::move(p.space).bindTo(AUI_SLOT(view)::setSpace);
        std::move(p.modifier).bindTo(AUI_SLOT(view)::setModifier);
        return view;
    }
};
/// [SpacerFixed_component]
}   // namespace aui


inline _<ASpacerFixed> declarative::SpacerFixed::operator()() {
    return aui::SpacerFixed::render({ .space = std::move(space) });
}
