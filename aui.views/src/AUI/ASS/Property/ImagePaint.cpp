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

#include "ImagePaint.h"
#include <AUI/Render/IRenderer.h>
#include <AUI/Render/RenderHints.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>

namespace ass::detail {
void drawImage(IRenderer& render, IDrawable& drawable, const ImagePaint& paint) {
    auto bounds = paint.bounds;
    if (bounds.x <= 0 || bounds.y <= 0) {
        return;
    }

    auto translate = [&](glm::vec2 offset) {
        render.setTransform(glm::translate(glm::mat4(1.f), glm::vec3 { offset, 0.f }));
    };
    auto drawTinted = [&](const IDrawable::Params& params) {
        RenderHints::PushColor color(render);
        render.setColor(paint.overlayColor);
        drawable.draw(render, params);
    };
    auto drawScaled = [&](glm::vec2 size) {
        drawTinted({
            .size = size * paint.scale,
            .repeat = paint.repeat,
            .imageRendering = paint.imageRendering,
        });
    };

    switch (paint.sizing) {
        case Sizing::FIT:
            drawScaled(bounds);
            break;
        case Sizing::FIT_PADDING: {
            bounds -= paint.padding.occupiedSize();
            if (bounds.x <= 0 || bounds.y <= 0) {
                break;
            }
            RenderHints::PushMatrix matrix(render);
            translate(paint.padding.leftTop());
            drawScaled(bounds);
            break;
        }
        case Sizing::TILE:
            if (paint.scale.x == 0.f || paint.scale.y == 0.f) {
                break;
            }
            drawTinted({
                .size = bounds,
                .cropUvBottomRight = glm::vec2(bounds) / paint.scale,
                .repeat = paint.repeat,
                .imageRendering = paint.imageRendering,
            });
            break;
        case Sizing::COVER:
        case Sizing::CONTAIN:
        case Sizing::CONTAIN_PADDING: {
            const bool padded = paint.sizing == Sizing::CONTAIN_PADDING;
            const auto offset = padded ? paint.padding.leftTop() : glm::ivec2(0);
            if (padded) {
                bounds -= paint.padding.occupiedSize();
            }

            const auto imageSize = drawable.getSizeHint();
            if (bounds.x <= 0 || bounds.y <= 0 || imageSize.x <= 0 || imageSize.y <= 0) {
                break;
            }

            const auto widthAtImageHeight = std::int64_t(bounds.x) * imageSize.y / bounds.y;
            const bool fitWidth = paint.sizing == Sizing::COVER ? widthAtImageHeight > imageSize.x
                                                                : widthAtImageHeight < imageSize.x;
            const glm::vec2 size = fitWidth ? glm::vec2(bounds.x, std::int64_t(bounds.x) * imageSize.y / imageSize.x)
                                            : glm::vec2(std::int64_t(bounds.y) * imageSize.x / imageSize.y, bounds.y);

            RenderHints::PushMatrix matrix(render);
            translate(glm::vec2(offset) + (glm::vec2(bounds) - size) / 2.f);
            drawScaled(size);
            break;
        }
        case Sizing::CROPPED:
            drawable.draw(render, {
                .size = bounds,
                .cropUvTopLeft = paint.cropUvTopLeft,
                .cropUvBottomRight = paint.cropUvBottomRight,
                .imageRendering = paint.imageRendering,
            });
            break;
        case Sizing::SPLIT_2X2: {
            const auto textureSize = glm::vec2(drawable.getSizeHint()) * paint.dpiScale;
            if (textureSize.x <= 0.f || textureSize.y <= 0.f || paint.scale.x == 0.f || paint.scale.y == 0.f) {
                break;
            }

            const auto chunk = glm::min(glm::vec2(bounds), textureSize) / 2.f;
            const auto cut = (textureSize - chunk * 2.f / paint.scale) / 2.f / textureSize;
            const auto farEdge = glm::vec2(bounds) - chunk;
            const auto middle = glm::vec2(bounds) - chunk * 2.f;
            auto drawChunk = [&](glm::vec2 offset, glm::vec2 size, glm::vec2 uv1, glm::vec2 uv2) {
                drawable.draw(render, {
                    .offset = offset,
                    .size = size,
                    .cropUvTopLeft = uv1,
                    .cropUvBottomRight = uv2,
                    .imageRendering = paint.imageRendering,
                    .renderingSize = textureSize,
                });
            };

            // Corners
            drawChunk({ 0.f, 0.f }, chunk, { 0.f, 0.f }, glm::vec2(0.5f) - cut);
            drawChunk({ farEdge.x, 0.f }, chunk, { 0.5f + cut.x, 0.f }, { 1.f, 0.5f - cut.y });
            drawChunk({ 0.f, farEdge.y }, chunk, { 0.f, 0.5f + cut.y }, { 0.5f - cut.x, 1.f });
            drawChunk(farEdge, chunk, glm::vec2(0.5f) + cut, { 1.f, 1.f });

            // Edges and center
            drawChunk({ chunk.x, 0.f }, { middle.x, chunk.y }, { 0.5f, 0.f }, { 0.5f, 0.5f - cut.y });
            drawChunk({ chunk.x, farEdge.y }, { middle.x, chunk.y }, { 0.5f, 0.5f + cut.y }, { 0.5f, 1.f });
            drawChunk({ 0.f, chunk.y }, { chunk.x, middle.y }, { 0.f, 0.5f }, { 0.5f, 0.5f });
            drawChunk({ farEdge.x, chunk.y }, { chunk.x, middle.y }, { 0.5f, 0.5f }, { 1.f, 0.5f });
            drawChunk(chunk, middle, { 0.5f, 0.5f }, { 0.5f, 0.5f });
            break;
        }
        case Sizing::CENTER:
        case Sizing::NONE: {
            const auto imageSize = glm::vec2(drawable.getSizeHint()) * paint.dpiScale;
            if (imageSize.x <= 0.f || imageSize.y <= 0.f) {
                break;
            }

            auto drawMasked = [&] {
                RenderHints::PushMask mask(render, [&] { render.rectangle(ASolidBrush {}, { 0.f, 0.f }, bounds); });
                drawScaled(glm::ivec2(imageSize));
            };
            if (paint.sizing == Sizing::CENTER) {
                RenderHints::PushMatrix matrix(render);
                translate((glm::vec2(bounds) - imageSize) / 2.f);
                drawMasked();
            } else {
                drawMasked();
            }
            break;
        }
    }
}
}   // namespace ass::detail
