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
// Created by alex2 on 03.01.2021.
//

#include "BackgroundImage.h"
#include "ImagePaint.h"

#include <AUI/ASS/AAssHelper.h>
#include <AUI/Platform/ASurface.h>

void ass::legacy::Property<ass::BackgroundImage>::draw(
    const ARenderContext& ctx, AView* view, const _<IDrawable>& drawable, const ass::BackgroundImage& info) {
    const auto& helper = view->getAssHelper();
    detail::ImagePaint paint {
        .bounds = view->getSize(),
        .sizing = info.sizing.orDefault(Sizing::FIT_PADDING),
        .overlayColor = info.overlayColor.orDefault(0xffffff_rgb),
        .repeat = info.rep.orDefault(Repeat::NONE),
        .scale = info.scale.orDefault(glm::vec2 { 1.f, 1.f }),
        .imageRendering = helper ? helper->imageRendering : ImageRendering::SMOOTH,
        .padding = view->getPadding(),
    };
    if (paint.sizing == Sizing::CROPPED && helper) {
        const auto& cropping = helper->background().cropping;
        paint.cropUvTopLeft = cropping.offset.orDefault({ 0.f, 0.f });
        paint.cropUvBottomRight = paint.cropUvTopLeft + cropping.size.orDefault({ 1.f, 1.f });
    }
    const bool split = paint.sizing == Sizing::SPLIT_2X2;
    if (split || ((paint.sizing == Sizing::CENTER || paint.sizing == Sizing::NONE) && drawable->isDpiDependent())) {
        auto* surface = ASurface::current();
        paint.dpiScale = surface ? surface->getDpiRatio() : 1.f;
        if (split) {
            const auto margin = info.dpiMargin.orDefault(1.f);
            paint.dpiScale = margin != 0.f ? paint.dpiScale / margin : 0.f;
        }
    }
    detail::drawImage(ctx.render, *drawable, paint);
}

void ass::legacy::Property<ass::BackgroundImage>::renderFor(AView* view, const ARenderContext& ctx) {
    auto& background = view->getAssHelper()->background();
    const auto& info = background.source;
    if (info.image &&
        std::visit(
            aui::lambda_overloaded {
              [](const _<IDrawable>& drawable) { return drawable != nullptr; },
              [](const AString& s) { return !s.empty(); } },
            *info.image)) {
        if (!background.drawable) {
            // resolve background image by url
            background.drawable = std::visit(
                aui::lambda_overloaded {
                  [](const _<IDrawable>& drawable) { return drawable; },
                  [](const AString& s) { return IDrawable::fromUrl(s); } },
                *info.image);
        }
        if (auto drawable = *background.drawable) {
            draw(ctx, view, drawable, info);
        }
    }
}

void ass::legacy::Property<ass::BackgroundImage>::applyFor(AView* view) {
    view->getAssHelper()->background().source = mInfo;
}

ass::legacy::PropertySlot ass::legacy::Property<ass::BackgroundImage>::getPropertySlot() const {
    return ass::legacy::PropertySlot::BACKGROUND_IMAGE;
}

AString ass::legacy::Property<ass::BackgroundImage>::toString() const {
    if (!mInfo.image) {
        return "BackgroundImage(empty)";
    }
    return "BackgroundImage({})"_format(std::visit(
        aui::lambda_overloaded {
          [](const _<IDrawable>& drawable) { return "IDrawable {}"_format(static_cast<void*>(drawable.get())); },
          [](const AString& url) { return url; },
        },
        *mInfo.image));
}
