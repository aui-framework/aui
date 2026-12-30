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
// Created by alex2 on 01.01.2021.
//

#include "AUI/Render/IRenderer.h"
#include "BoxShadowInner.h"


void ass::legacy::Property<ass::BoxShadowInner>::renderFor(AView* view, const ARenderContext& ctx) {
    ctx.render.boxShadowInner({0, 0},
                             glm::vec2(view->getSize()),
                             mInfo.blurRadius,
                             mInfo.spreadRadius,
                             view->getBorderRadius(),
                             mInfo.color,
                             {mInfo.offsetX.getValuePx(), mInfo.offsetY.getValuePx()});
}

ass::legacy::PropertySlot ass::legacy::Property<ass::BoxShadowInner>::getPropertySlot() const {
    return ass::legacy::PropertySlot::SHADOW_INNER;
}

bool ass::legacy::Property<ass::BoxShadowInner>::isNone() {
    return mInfo.color.isFullyTransparent();
}
namespace ass {
Modifier operator|(Modifier thiz, BoxShadowInner value) {
    thiz.renderBehind([value = std::move(value)](ass::Modifier::RenderCtx ctx) {
        ctx.render.boxShadowInner({0, 0},
                                 glm::vec2(ctx.size),
                                 value.blurRadius,
                                 value.spreadRadius,
                                 0.f,
                                 value.color,
                                 {value.offsetX.getValuePx(), value.offsetY.getValuePx()});
    });
    return thiz;
}
}   // namespace ass
