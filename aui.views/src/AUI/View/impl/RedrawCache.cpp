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

#include "RedrawCache.h"
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/ASurface.h>
#include <AUI/Render/ABrush.h>
#include <AUI/Render/ACanvasRecording.h>
#include <AUI/Render/APaint.hpp>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ITexture.h>
#include <AUI/Util/ARaiiHelper.h>
#include <AUI/View/AView.h>
#include <AUI/View/AViewContainerBase.h>

using namespace aui::view::impl;

namespace {
constexpr auto EXTRA_OFFSET = 8;

APaint texturePaint(const _<ITexture>& texture) {
    return APaint { ATexturedBrush { texture, {}, {}, ImageRendering::PIXELATED, Repeat::NONE, true } };
}

bool hasHighlightRedrawRequests() {
    if (auto surface = ASurface::current()) {
        if (auto& p = surface->profiling()) [[unlikely]] {
            return p->highlightRedrawRequests;
        }
    }
    return false;
}
}   // namespace

RedrawCache::RedrawCache(AView& owner, RenderContents renderContents)
  : mOwner(owner), mRenderContents(std::move(renderContents)) {}

RedrawCache::~RedrawCache() = default;

void RedrawCache::setEnabled(bool enabled) {
    if (mEnabled == enabled) {
        return;
    }
    mEnabled = enabled;
    releaseTextures();
}

bool RedrawCache::hasPixels() const noexcept {
    return mEnabled && mTexture && mTexture->getSize() == glm::u32vec2(mOwner.getSize());
}

void RedrawCache::releaseTextures() {
    mTexture = nullptr;
    mSpareTexture = nullptr;
    mInvalidArea.reset();
    mPendingScroll = {};
}

AOptional<ARect<int>> RedrawCache::invalidate(ARect<int> area) {
    if (!mEnabled) {
        return area;
    }
    // the texture clips the contents
    area.p1 = glm::max(area.p1, glm::ivec2(0));
    area.p2 = glm::min(area.p2, mOwner.getSize());
    if (glm::any(glm::greaterThanEqual(area.p1, area.p2))) {
        return std::nullopt;
    }
    addInvalidArea(area);
    requestOffscreenRedraw();
    return area;
}

void RedrawCache::scroll(glm::ivec2 delta) {
    if (!hasPixels() || delta == glm::ivec2(0)) {
        return;
    }
    const auto size = mOwner.getSize();
    mPendingScroll += delta;
    if (glm::any(glm::greaterThanEqual(glm::abs(mPendingScroll), size))) {
        // nothing of the old pixels stays in view
        mPendingScroll = {};
        invalidateAll();
        return;
    }

    if (mInvalidArea) {
        mInvalidArea->translate(-delta);
    }

    // the strips that came into view
    if (delta.y > 0) {
        addInvalidArea({ .p1 = { 0, size.y - delta.y }, .p2 = size });
    } else if (delta.y < 0) {
        addInvalidArea({ .p1 = { 0, 0 }, .p2 = { size.x, -delta.y } });
    }
    if (delta.x > 0) {
        addInvalidArea({ .p1 = { size.x - delta.x, 0 }, .p2 = size });
    } else if (delta.x < 0) {
        addInvalidArea({ .p1 = { 0, 0 }, .p2 = { -delta.x, size.y } });
    }
    requestOffscreenRedraw();
}

void RedrawCache::render(ARenderContext ctx) {
    if (!mEnabled) {
        mRenderContents(ctx);
        return;
    }
    if (dynamic_cast<aui::ICanvasRecorder*>(&ctx.canvas)) {
        // the cached texture holds pixels of this renderer; a recording needs the drawing itself
        const auto bounds = ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, mOwner.getSize());
        ctx.canvas.pushClipRect(bounds);
        ctx.clipRect = bounds;
        mRenderContents(ctx);
        ctx.canvas.popClipRect();
        return;
    }
    if (!hasPixels() || mPendingScroll != glm::ivec2(0)) {
        drawOffscreen(ctx);
    }
    if (mTexture) {
        ctx.canvas.rectangle(texturePaint(mTexture), { 0, 0 }, mOwner.getSize());
    }
}

void RedrawCache::addInvalidArea(ARect<int> area) {
    if (mInvalidArea) {
        mInvalidArea->p1 = glm::min(mInvalidArea->p1, area.p1);
        mInvalidArea->p2 = glm::max(mInvalidArea->p2, area.p2);
    } else {
        mInvalidArea = area;
    }
}

void RedrawCache::invalidateAll() {
    mInvalidArea = ARect<int>::fromTopLeftPositionAndSize({ 0, 0 }, mOwner.getSize());
    requestOffscreenRedraw();
}

void RedrawCache::requestOffscreenRedraw() {
    if (std::exchange(mOffscreenRedrawRequested, true)) {
        return;
    }
    auto surface = ASurface::current();
    // not owned by a shared pointer yet (e.g., invalidated in a constructor): there are no pixels to update anyway,
    // render() draws everything
    auto self = mOwner.weak_from_this().lock();
    if (!surface || !self) {
        mOffscreenRedrawRequested = false;
        return;
    }
    surface->beforeFrameQueue().enqueue([this, self = std::move(self)](ARenderContext rc) {
        if (!mEnabled || (!mInvalidArea && mPendingScroll == glm::ivec2(0))) {
            mOffscreenRedrawRequested = false;
            return;
        }
        drawOffscreen(rc);
    });
}

void RedrawCache::applyPendingScroll(ARenderContext rc) {
    if (mPendingScroll == glm::ivec2(0)) {
        return;
    }
    const auto size = mOwner.getSize();
    if (!mSpareTexture || mSpareTexture->getSize() != glm::u32vec2(size)) {
        mSpareTexture = rc.backend.createTexture(size);
    }
    {
        auto pass = rc.backend.beginOffscreen(mSpareTexture);
        auto ctx = pass->context();
        ctx.canvas.clear();
        ctx.canvas.rectangle(texturePaint(mTexture), glm::vec2(-mPendingScroll), size);
        rc.backend.endOffscreen(std::move(pass));
    }
    std::swap(mTexture, mSpareTexture);
    mPendingScroll = {};
}

void RedrawCache::drawOffscreen(ARenderContext rc) {
    AUI_DEFER { mOffscreenRedrawRequested = false; };
    const auto size = mOwner.getSize();
    if (glm::any(glm::equal(size, glm::ivec2(0)))) {
        releaseTextures();
        return;
    }

    if (!hasPixels()) {
        mTexture = rc.backend.createTexture(size);
        mSpareTexture = nullptr;
        mInvalidArea.reset();   // render everything
        mPendingScroll = {};
    } else {
        applyPendingScroll(rc);
        if (!mInvalidArea) {
            return;
        }
    }

    auto offscreenPass = rc.backend.beginOffscreen(mTexture);
    auto contextOfTheView = offscreenPass->context();

    AUI_DEFER {
        rc.backend.endOffscreen(std::move(offscreenPass));
        mInvalidArea.reset();
    };

    // TODO: this partial redraw (expand the invalid area, clear it, clip by it, highlight it) duplicates
    //  AWindow::doDrawWindow. Kept apart for now: the window is going to pass its redrawn area on as a damage rect of
    //  the swapchain present (XPutImage/SetDIBitsToDevice of a rect, IDXGISwapChain1::Present1 dirty rects,
    //  VK_KHR_incremental_present), so both should share one helper that returns the area actually redrawn.
    const bool highlightRedrawRequests = hasHighlightRedrawRequests();

    AOptional<ARect<int>> expandedArea;
    if (mInvalidArea) {
        expandedArea = *mInvalidArea;
        expandedArea->p1 = glm::max(expandedArea->p1 - EXTRA_OFFSET, glm::ivec2(0));
        expandedArea->p2 = glm::min(expandedArea->p2 + EXTRA_OFFSET, size);
    }

    if (!highlightRedrawRequests && expandedArea) {
        auto clipRect = ARect<float>::fromTopLeftPositionAndSize(expandedArea->min(), expandedArea->size());
        contextOfTheView.clipRect = clipRect;
        contextOfTheView.canvas.pushClipRect(clipRect);
        APaint clearPaint;
        clearPaint.blending = Blending::CLEAR;
        contextOfTheView.canvas.rectangle(clearPaint, expandedArea->min(), expandedArea->size());
    } else {
        contextOfTheView.canvas.clear();
    }

    try {
        mRenderContents(contextOfTheView);
    } catch (const AException& e) {
        ALogger::err("RedrawCache") << "Unable to render the view: " << e;
    }

    if (highlightRedrawRequests && expandedArea) {
        contextOfTheView.canvas.rectangle(
            APaint { ASolidBrush { 0x40ff00ff_argb } }, expandedArea->min(), expandedArea->size());
    }
}
