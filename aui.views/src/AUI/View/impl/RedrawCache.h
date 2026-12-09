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

#include <functional>
#include <glm/glm.hpp>
#include <AUI/Common/AOptional.h>
#include <AUI/Geometry2D/ARect.h>
#include <AUI/Render/ARenderContext.h>

class AView;
class ITexture;

namespace aui::view::impl {

/**
 * @brief Keeps the pixels of a view in a texture of the view's size and renders again only what was invalidated.
 * @details
 * Used by [declarative::RedrawBoundary] and [AScrollAreaViewport]. The owner forwards its markPixelDataInvalid() to
 * invalidate() and its render() to render(); the contents are drawn with the callback given to the constructor.
 *
 * The owner must be managed by a shared pointer: redrawing the texture is deferred to the before frame queue of the
 * surface, which keeps the owner alive.
 */
class API_AUI_VIEWS RedrawCache {
public:
    using RenderContents = std::function<void(ARenderContext)>;

    RedrawCache(AView& owner, RenderContents renderContents);
    ~RedrawCache();

    /**
     * @brief When disabled, the texture is released and render() draws the contents directly.
     */
    void setEnabled(bool enabled);

    [[nodiscard]]
    bool isEnabled() const noexcept {
        return mEnabled;
    }

    /**
     * @brief Whether the texture holds the pixels of the contents, so that scroll() can move them.
     */
    [[nodiscard]]
    bool hasPixels() const noexcept;

    /**
     * @brief Marks the area of the texture to be rendered again.
     * @param area area in the owner's coordinates.
     * @return the area of the owner its parent has to compose again (the given one clipped by the texture), or nothing.
     * The owner passes it on with AView::markPixelDataInvalid.
     */
    [[nodiscard]]
    AOptional<ARect<int>> invalidate(ARect<int> area);

    /**
     * @brief The contents moved by `-delta` (i.e., were scrolled by `delta`).
     * @details
     * The pixels already in the texture are moved by `-delta`. Only the strips that came into view are rendered again.
     * Invalidations made before the call are moved along with the pixels. The owner has to make its parent compose
     * all of its pixels again.
     */
    void scroll(glm::ivec2 delta);

    /**
     * @brief Draws the texture, or the contents themselves when disabled or when the canvas records.
     */
    void render(ARenderContext ctx);

private:
    AView& mOwner;
    RenderContents mRenderContents;
    bool mEnabled = false;
    _<ITexture> mTexture;
    _<ITexture> mSpareTexture;
    AOptional<ARect<int>> mInvalidArea;
    glm::ivec2 mPendingScroll{ 0 };
    bool mOffscreenRedrawRequested = false;

    void addInvalidArea(ARect<int> area);
    void invalidateAll();
    void requestOffscreenRedraw();
    void drawOffscreen(ARenderContext ctx);
    void applyPendingScroll(ARenderContext ctx);
    void releaseTextures();
};

}   // namespace aui::view::impl
