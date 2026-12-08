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

#include <AUI/Render/ACanvasRecording.h>
#include <AUI/Render/ABrush.h>
#include <AUI/Render/APaint.hpp>
#include <AUI/Util/ALayoutInflater.h>
#include <AUI/Util/ARaiiHelper.h>
#include "AScrollAreaViewport.h"
#include "AUI/Common/SharedPtrTypes.h"
#include "AUI/Platform/AWindow.h"
#include "AUI/Render/RenderHints.h"
#include "AUI/View/AView.h"

static constexpr auto RENDER_TO_TEXTURE_THRESHOLD_AREA = 128 * 128;

class AScrollAreaViewport::Inner : public AViewContainer {
public:
    Inner() { addAssName("AScrollAreaViewportInner"); }
};

AScrollAreaViewport::AScrollAreaViewport() {
    addAssName("AScrollAreaViewport");
    addView(mInner = _new<Inner>());
}

AScrollAreaViewport::~AScrollAreaViewport() {}

void AScrollAreaViewport::setContents(_<AView> content) {
    ALayoutInflater::inflate(mInner, content);
    mContents = std::move(content);
    mInner->setSkipUntilLayoutUpdate(false);
    mInner->setPosition(-glm::ivec2(mScroll));
    requestLayout();
    redraw();
}

void AScrollAreaViewport::setScrollSurfaceSize(glm::ivec2 size) {
    size = glm::max(size, glm::ivec2(0));
    if (mScrollSurfaceSize == size) {
        return;
    }
    mScrollSurfaceSize = size;
    requestLayout();
    redraw();
}

glm::ivec2 AScrollAreaViewport::onIntrinsicMeasure(AConstraints constraints) {
    if (constraints.isInlineTight() && constraints.maxInline == 0) {
        return { 0, constraints.minBlock };
    }
    return mInner->measure(constraints);
}

AMinMaxAxis AScrollAreaViewport::onComputeIntrinsicMinMaxAxis(int height) { return mInner->computeMinMaxAxis(height); }

void AScrollAreaViewport::onLayout(glm::ivec2 size) {
    mInner->setSkipUntilLayoutUpdate(false);
    // mScrollSurfaceSize is set by AScrollArea::onLayout; fall back to the viewport's own size so that expanding
    // children fill the viewport when the content is smaller than it.
    const glm::ivec2 innerSize = glm::max(mScrollSurfaceSize, size);
    mInner->layout(-glm::ivec2(mScroll), innerSize);

    if (mInner->getSize().x * mInner->getSize().y >= RENDER_TO_TEXTURE_THRESHOLD_AREA) {
        if (!mRenderToTexture) {
            mRenderToTexture.emplace();
        } else if (mRenderToTexture->texture && mRenderToTexture->texture->getSize() != glm::u32vec2(getSize())) {
            mRenderToTexture->texture = nullptr;
            mRenderToTexture->invalidArea.reset();
            mOffscreenRedrawRequested = false;
        }
    } else {
        mRenderToTexture.reset();
        mOffscreenRedrawRequested = false;
    }
}

void AScrollAreaViewport::render(ARenderContext ctx) {
    if (mRenderToTexture && dynamic_cast<aui::ICanvasRecorder*>(&ctx.canvas)) {
        // the cached texture holds pixels of this renderer; a recording needs the drawing itself
        const auto bounds = ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, getSize());
        ctx.canvas.pushClipRect(bounds);
        ctx.clipRect = bounds;
        AViewContainerBase::render(ctx);
        ctx.canvas.popClipRect();
    } else if (mRenderToTexture) {
        if (!mRenderToTexture->texture || mRenderToTexture->texture->getSize() != glm::u32vec2(getSize())) {
            drawOffscreen(ctx);
        }
        if (mRenderToTexture->texture) {
            ctx.canvas.rectangle(APaint{ATexturedBrush{mRenderToTexture->texture, {}, {}, {}, {}, true}}, {0, 0}, getSize());
        }
        mRedrawRequested = false;
    } else {
        AViewContainerBase::render(ctx);
    }
}

void AScrollAreaViewport::markPixelDataInvalid(ARect<int> invalidArea) {
    if (mRenderToTexture) {
        if (mRenderToTexture->invalidArea) {
            mRenderToTexture->invalidArea->p1 = glm::min(mRenderToTexture->invalidArea->p1, invalidArea.p1);
            mRenderToTexture->invalidArea->p2 = glm::max(mRenderToTexture->invalidArea->p2, invalidArea.p2);
        } else {
            mRenderToTexture->invalidArea = invalidArea;
        }
        if (!std::exchange(mOffscreenRedrawRequested, true)) {
            AWindow::current()->beforeFrameQueue().enqueue([this, self = aui::ptr::shared_from_this(this)](ARenderContext rc) {
                if (!mRenderToTexture) {
                    mOffscreenRedrawRequested = false;
                    return;
                }
                if (!mRenderToTexture->invalidArea) {
                    mOffscreenRedrawRequested = false;
                    return;
                }
                drawOffscreen(rc);
            });
        }
        AUI_NULLSAFE(mParent)->markPixelDataInvalid(ARect<int>::fromTopLeftPositionAndSize(getPosition(), getSize()));
        return;
    }

    AViewContainerBase::markPixelDataInvalid(invalidArea);
}

void AScrollAreaViewport::drawOffscreen(ARenderContext rc) {
    if (!mRenderToTexture) {
        mOffscreenRedrawRequested = false;
        return;
    }

    if (glm::any(glm::equal(getSize(), glm::ivec2(0)))) {
        mRedrawRequested = false;
        mOffscreenRedrawRequested = false;
        mRenderToTexture->invalidArea.reset();
        return;
    }

    if (!mRenderToTexture->texture || mRenderToTexture->texture->getSize() != glm::u32vec2(getSize())) {
        mRenderToTexture->texture = rc.backend.createTexture(getSize());
        mRenderToTexture->invalidArea.reset();
    }

    auto offscreenPass = rc.backend.beginOffscreen(mRenderToTexture->texture);
    auto contextOfTheView = offscreenPass->context();

    AUI_DEFER {
        rc.backend.endOffscreen(std::move(offscreenPass));
        mRenderToTexture->invalidArea.reset();
        mOffscreenRedrawRequested = false;
    };

    bool highlightRedrawRequests = false;
    if (auto window = AWindow::current()) {
        if (auto& p = window->profiling()) [[unlikely]] {
            highlightRedrawRequests = p->highlightRedrawRequests;
        }
    }

    if (!highlightRedrawRequests && mRenderToTexture->invalidArea) {
        ARect<int> expandedArea = mRenderToTexture->invalidArea.value();
        expandedArea.p1 -= 8;
        expandedArea.p2 += 8;
        auto clipRect = ARect<float>::fromTopLeftPositionAndSize(expandedArea.min(), expandedArea.size());
        contextOfTheView.clipRect = clipRect;
        contextOfTheView.canvas.pushClipRect(clipRect);
        APaint clear_paint;
        clear_paint.blending = Blending::CLEAR;
        contextOfTheView.canvas.rectangle(clear_paint, expandedArea.min(), expandedArea.size());
    } else {
        contextOfTheView.canvas.clear();
    }

    try {
        AViewContainerBase::render(contextOfTheView);
    } catch (const AException& e) {
        ALogger::err("AScrollAreaViewport") << "Unable to render viewport: " << e;
    }

    if (highlightRedrawRequests && mRenderToTexture->invalidArea) {
        ARect<int> expandedArea = mRenderToTexture->invalidArea.value();
        expandedArea.p1 -= 8;
        expandedArea.p2 += 8;
        contextOfTheView.canvas.rectangle(APaint{ASolidBrush{0x40ff00ff_argb}}, expandedArea.min(), expandedArea.size());
    }
}

void AScrollAreaViewport::updateContentsScroll() {
    mInner->setSkipUntilLayoutUpdate(false);
    mInner->setPosition(-glm::ivec2(mScroll));
    emit mScrollChanged(mScroll);
    redraw();
}
