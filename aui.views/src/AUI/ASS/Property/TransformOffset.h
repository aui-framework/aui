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

//
// Created by alex2 on 07.01.2021.
//

#pragma once

#include <AUI/Util/AMetric.h>
#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass {

/**
 * @brief Controls the rendering offset transform of AView.
 * @ingroup ass_properties
 */
struct TransformOffset {
    static constexpr bool IS_BACKGROUND = false;
    API_AUI_VIEWS void draw(Modifier::RenderCtx ctx) const;

    AMetric offsetX;
    AMetric offsetY;

    TransformOffset(const AMetric& offsetX, const AMetric& offsetY) : offsetX(offsetX), offsetY(offsetY) {}
};

namespace legacy {
template <>
struct API_AUI_VIEWS Property<TransformOffset> : IPropertyBase, IStringable {
private:
    TransformOffset mInfo;

public:
    Property(const TransformOffset& info) : mInfo(info) {}
    void renderFor(AView* view, const ARenderContext& ctx) override;

    PropertySlot getPropertySlot() const override;

    void updateInvalidPixelRect(ARect<int>& invalidRect) const override;

    [[nodiscard]]
    const auto& value() const noexcept {
        return mInfo;
    }

    AString toString() const override {
        return "TransformOffset(x={}, y={})"_format(mInfo.offsetX, mInfo.offsetY);
    }
};
}   // namespace legacy

API_AUI_VIEWS Modifier operator|(Modifier thiz, TransformOffset value);
}   // namespace ass
