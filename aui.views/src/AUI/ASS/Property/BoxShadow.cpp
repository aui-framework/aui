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

#include "BoxShadow.h"
#include "AUI/Render/IRenderer.h"


void ass::legacy::Property<ass::BoxShadow>::renderFor(AView* view, const ARenderContext& ctx) {
    ctx.render.boxShadow({mInfo.offsetX.getValuePx() - mInfo.spreadRadius.getValuePx(),
                       mInfo.offsetY.getValuePx() - mInfo.spreadRadius.getValuePx()},
                      glm::vec2(view->getSize()) + mInfo.spreadRadius.getValuePx() * 2.f,
                       mInfo.blurRadius,
                       mInfo.color);
}

ass::legacy::PropertySlot ass::legacy::Property<ass::BoxShadow>::getPropertySlot() const {
    return ass::legacy::PropertySlot::SHADOW;
}

bool ass::legacy::Property<ass::BoxShadow>::isNone() {
    return mInfo.color.isFullyTransparent();
}

void ass::legacy::Property<ass::BoxShadow>::updateInvalidPixelRect(ARect<int>& invalidRect) const {
    auto shadowRect = ARect<int>::fromCenterPositionAndSize(invalidRect.center(), glm::vec2(invalidRect.size()) * float(mInfo.spreadRadius));
    shadowRect.translate({mInfo.offsetX, mInfo.offsetY});
    invalidRect.p1 = glm::min(invalidRect.p1, shadowRect.p1);
    invalidRect.p2 = glm::max(invalidRect.p2, shadowRect.p2);
}
namespace ass {
Modifier operator|(Modifier thiz, BoxShadow value) {
    thiz.renderBehind([value = std::move(value)](ass::Modifier::RenderCtx ctx) {
        ctx.render.boxShadow({value.offsetX.getValuePx() - value.spreadRadius.getValuePx(),
                           value.offsetY.getValuePx() - value.spreadRadius.getValuePx()},
                          glm::vec2(ctx.size) + value.spreadRadius.getValuePx() * 2.f,
                           value.blurRadius,
                           value.color);
    });
    return thiz;
}
}   // namespace ass
