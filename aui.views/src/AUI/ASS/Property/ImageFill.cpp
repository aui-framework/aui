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

#include "ImageFill.h"
#include "ImagePaint.h"
#include <AUI/Platform/ASurface.h>

namespace ass {

Modifier operator|(Modifier thiz, ImageFill value) {
    auto drawable = std::visit(
        aui::lambda_overloaded {
          [](const _<IDrawable>& drawable) { return drawable; },
          [](const AString& drawable) { return IDrawable::fromUrl(drawable); },
        },
        value.image);

    if (drawable == nullptr) {
        return thiz;
    }

    thiz.renderBehind([value = std::move(value), drawable = std::move(drawable)](Modifier::RenderCtx ctx) {
        detail::ImagePaint paint {
            .bounds = ctx.size,
            .sizing = value.sizing,
            .overlayColor = value.overlayColor,
            .repeat = value.repeat,
            .scale = value.scale,
            .imageRendering = value.imageRendering,
        };
        switch (value.sizing) {
            case Sizing::FIT_PADDING:
            case Sizing::CONTAIN_PADDING:
                if (ctx.view) {
                    paint.padding = ctx.view->getPadding();
                }
                break;
            case Sizing::CENTER:
            case Sizing::NONE:
                if (auto* surface = ctx.render.getWindow(); surface && drawable->isDpiDependent()) {
                    paint.dpiScale = surface->getDpiRatio();
                }
                break;
            case Sizing::SPLIT_2X2:
                paint.dpiScale = value.dpiMargin != 0.f ? ctx.render.getRenderScale() / value.dpiMargin : 0.f;
                break;
            default:
                break;
        }
        detail::drawImage(ctx.render, *drawable, paint);
    });
    return thiz;
}

}   // namespace ass
