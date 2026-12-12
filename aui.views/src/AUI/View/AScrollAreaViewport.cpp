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

AScrollAreaViewport::AScrollAreaViewport()
  : mRedrawCache(*this, [this](ARenderContext ctx) { AViewContainerBase::render(ctx); }) {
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

    mRedrawCache.setEnabled(mInner->getSize().x * mInner->getSize().y >= RENDER_TO_TEXTURE_THRESHOLD_AREA);
}

void AScrollAreaViewport::render(ARenderContext ctx) {
    mRedrawCache.render(ctx);
    mRedrawRequested = false;
}

void AScrollAreaViewport::markPixelDataInvalid(ARect<int> invalidArea) {
    if (mScrollingCachedPixels) {
        // the cache moves the pixels; the parent only needs to compose all of them again
        AViewContainerBase::markPixelDataInvalid(ARect<int>::fromTopLeftPositionAndSize({ 0, 0 }, getSize()));
        return;
    }
    if (auto area = mRedrawCache.invalidate(invalidArea)) {
        AViewContainerBase::markPixelDataInvalid(*area);
    }
}

void AScrollAreaViewport::updateContentsScroll() {
    mInner->setSkipUntilLayoutUpdate(false);
    const auto newPosition = -glm::ivec2(mScroll);
    if (mRedrawCache.hasPixels()) {
        const auto delta = mInner->getPosition() - newPosition;
        {
            mScrollingCachedPixels = true;
            AUI_DEFER { mScrollingCachedPixels = false; };
            mInner->setPosition(newPosition);
            redraw();
        }
        mRedrawCache.scroll(delta);
    } else {
        mInner->setPosition(newPosition);
        redraw();
    }
    emit mScrollChanged(mScroll);
}
