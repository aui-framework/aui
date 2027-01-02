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

#include "Stroke.h"
#include <AUI/Render/IRenderer.h>
#include <AUI/Render/ABrush.h>
#include <cmath>

namespace ass {

void Stroke::draw(Modifier::RenderCtx ctx) const {
    auto size = glm::vec2(ctx.size);
    float radius = std::visit(aui::lambda_overloaded{
        [](const AShapeRoundedRectangle& r) { return r.radius.getValuePx(); },
        [](const AShapeRectangle&) { return 0.f; },
    }, shape);
    const auto pixels = width.getValuePx();
    if (pixels >= 0.f) {
        const auto thickness = pixels == 0.f ? 1.f : std::ceil(pixels);
        ctx.render.roundedRectangleBorder(ASolidBrush { color }, {}, size, radius, thickness);
    }
}

Modifier operator|(Modifier thiz, Stroke value) {
    thiz.renderAbove([value = std::move(value)](Modifier::RenderCtx ctx) {
        value.draw(ctx);
    });
    return thiz;
}

} // namespace ass
