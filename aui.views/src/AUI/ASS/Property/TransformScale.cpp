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


#include "TransformScale.h"
#include "AUI/Render/IRenderer.h"
#include <glm/gtc/matrix_transform.hpp>

void ass::legacy::Property<ass::TransformScale>::renderFor(AView* view, const ARenderContext& ctx) {
    auto pivot = view->getSize() / 2;
    glm::mat4 m(1.f);
    m = glm::translate(m, glm::vec3(pivot, 0.f));
    m = glm::scale(m, glm::vec3(mInfo.scale, 1.0f));
    m = glm::translate(m, glm::vec3(-pivot, 0.f));
    ctx.render.setTransform(m);
}

ass::legacy::PropertySlot ass::legacy::Property<ass::TransformScale>::getPropertySlot() const {
    return ass::legacy::PropertySlot::TRANSFORM_SCALE;
}

void ass::legacy::Property<ass::TransformScale>::updateInvalidPixelRect(ARect<int>& invalidRect) const {
    invalidRect = ARect<int>::fromCenterPositionAndSize(invalidRect.center(), glm::vec2(invalidRect.size()) * mInfo.scale);
}

namespace ass {
void TransformScale::draw(Modifier::RenderCtx ctx) const {
    auto pivot = glm::vec2(ctx.size) / 2.f;
    glm::mat4 m(1.f);
    m = glm::translate(m, glm::vec3(pivot, 0.f));
    m = glm::scale(m, glm::vec3(scale, 1.0f));
    m = glm::translate(m, glm::vec3(-pivot, 0.f));
    ctx.render.setTransform(m);
}

Modifier operator|(Modifier modifier, TransformScale value) {
    modifier.renderBehind([value = std::move(value)](Modifier::RenderCtx ctx) { value.draw(ctx); });
    return modifier;
}
}   // namespace ass
