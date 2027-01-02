// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Sizing.h"
#include <AUI/Image/IDrawable.h>
#include <AUI/Common/ABoxFields.h>

namespace ass::detail {
struct ImagePaint {
    glm::ivec2 bounds;
    Sizing sizing = Sizing::FIT;
    AColor overlayColor = AColor::WHITE;
    Repeat repeat = Repeat::NONE;
    glm::vec2 scale { 1.f };
    ImageRendering imageRendering = ImageRendering::SMOOTH;
    float dpiScale = 1.f;
    ABoxFields padding {};
    glm::vec2 cropUvTopLeft { 0.f, 0.f };
    glm::vec2 cropUvBottomRight { 1.f, 1.f };
};

void drawImage(IRenderer& render, IDrawable& drawable, const ImagePaint& paint);
}   // namespace ass::detail
