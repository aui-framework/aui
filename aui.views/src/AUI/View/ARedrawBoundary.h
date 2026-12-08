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

#pragma once

#include "AViewContainerBase.h"
#include "impl/RedrawCache.h"

/**
 * @brief Renders its contents to a texture and redraws only the parts of it that were invalidated.
 * @ingroup views_containment
 * @details
 * Isolates redraws in both directions:
 *
 * - a redraw of something outside (a parent, a sibling under the same pixels, an animation around) draws the texture
 *   instead of rendering the contents again;
 * - a redraw of something inside renders again only the invalidated area of the texture.
 *
 * Wrap a part of the UI that is expensive to render and rarely changes, or the opposite: a small part that changes
 * often, so it does not make its surroundings render again. The texture costs `width * height * 4` bytes of video
 * memory, so do not wrap what is cheap to render anyway.
 *
 * The contents occupy the whole boundary and are clipped by its bounds.
 *
 * ```cpp
 * _new<ARedrawBoundary>(Vertical {
 *     Label { "Rendered once" },
 *     _new<AExpensiveChart>(),
 * })
 * ```
 *
 * [AScrollArea] does the same for its viewport, and also moves the pixels when scrolled.
 */
class API_AUI_VIEWS ARedrawBoundary : public AViewContainerBase {
public:
    ARedrawBoundary();
    explicit ARedrawBoundary(_<AView> contents);
    ~ARedrawBoundary() override;

    void setContents(_<AView> contents);

    [[nodiscard]]
    const _<AView>& contents() const noexcept {
        return mContents;
    }

    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;
    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override;
    void onLayout(glm::ivec2 size) override;
    void render(ARenderContext ctx) override;
    void markPixelDataInvalid(ARect<int> invalidArea) override;

private:
    _<AView> mContents;
    aui::view::impl::RedrawCache mRedrawCache;
};
