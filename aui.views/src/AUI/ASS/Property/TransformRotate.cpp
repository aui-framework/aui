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


#include "TransformRotate.h"
#include <AUI/Render/ACanvas.hpp>
#include <glm/gtc/matrix_transform.hpp>

void ass::prop::Property<ass::TransformRotate>::renderFor(AView* view, const ARenderContext& ctx) {
    glm::mat4 m(1.f);
    applyTransform(m, view->getSize());
    ctx.canvas.setTransform(m);
}

void ass::prop::Property<ass::TransformRotate>::applyTransform(glm::mat4& transform, glm::ivec2 viewSize) const {
    auto pivot = viewSize / 2;
    transform = glm::translate(transform, glm::vec3(pivot, 0.f));
    transform = glm::rotate(transform, mInfo.angle.radians(), glm::vec3{0, 0, 1});
    transform = glm::translate(transform, glm::vec3(-pivot, 0.f));
}

ass::prop::PropertySlot ass::prop::Property<ass::TransformRotate>::getPropertySlot() const {
    return ass::prop::PropertySlot::TRANSFORM_ROTATE;
}
