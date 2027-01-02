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

#include "ALinearLayout.h"
#include <AUI/Util/ALayoutDirection.h>


/**
 * @brief Places views in a row.
 * @ingroup layout-managers
 * @details
 *
 * |             |                               |
 * |-------------|-------------------------------|
 * | Declarative notation | `aui::Horizontal {} += { ... }` |
 *
 * Horizontal layout manager places views in a row, fitting their height to the container's height.
 * Use `aui::Horizontal` to place children in a declarative tree.
 * ```cpp
 * using namespace aui;
 * setContents(Horizontal {} += {
 *     Button {} += { Label { .text = "1" }, },
 *     Button {} += { Label { .text = "2" }, },
 *     Button {} += { Label { .text = "3" }, },
 * });
 * ```
 *
 * <img src="https://github.com/aui-framework/aui/raw/master/docs/imgs/Screenshot_20210714_035347.png">
 * <img src="https://github.com/aui-framework/aui/raw/master/docs/imgs/horizontal.jpg">
 */
class API_AUI_VIEWS AHorizontalLayout : public ALinearLayout<> {
private:
    int mSpacing = 0;
    AOptional<aui::detail::LinearAlignment> mAlignment;

public:
    // for template<> logic
    static constexpr ALayoutDirection DIRECTION = ALayoutDirection::HORIZONTAL;

    AHorizontalLayout() {
    }

    AHorizontalLayout(int spacing) : mSpacing(spacing) {
    }

    explicit AHorizontalLayout(aui::detail::LinearAlignment alignment) : mAlignment(alignment) {}

    void layout(int x, int y, int width, int height) override;

    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override;

    void setSpacing(int spacing) override;

    [[nodiscard]]
    int getSpacing() const override { return mSpacing; }

    ALayoutDirection getLayoutDirection() override;
};
