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

#include "ARedrawBoundary.h"

ARedrawBoundary::ARedrawBoundary()
  : mRedrawCache(*this, [this](ARenderContext ctx) { AViewContainerBase::render(ctx); }) {
    addAssName("ARedrawBoundary");
    mRedrawCache.setEnabled(true);
}

ARedrawBoundary::ARedrawBoundary(_<AView> contents) : ARedrawBoundary() { setContents(std::move(contents)); }

ARedrawBoundary::~ARedrawBoundary() = default;

void ARedrawBoundary::setContents(_<AView> contents) {
    if (mContents) {
        removeView(mContents);
    }
    mContents = std::move(contents);
    if (mContents) {
        addView(mContents);
    }
    requestLayout();
    redraw();
}

glm::ivec2 ARedrawBoundary::onIntrinsicMeasure(AConstraints constraints) {
    if (!mContents) {
        return { constraints.minInline, constraints.minBlock };
    }
    return mContents->measure(constraints);
}

AMinMaxAxis ARedrawBoundary::onComputeIntrinsicMinMaxAxis(int height) {
    if (!mContents) {
        return {};
    }
    return mContents->computeMinMaxAxis(height);
}

void ARedrawBoundary::onLayout(glm::ivec2 size) {
    if (mContents) {
        mContents->layout({ 0, 0 }, size);
    }
}

void ARedrawBoundary::render(ARenderContext ctx) {
    mRedrawCache.render(ctx);
    mRedrawRequested = false;
}

void ARedrawBoundary::markPixelDataInvalid(ARect<int> invalidArea) {
    if (auto area = mRedrawCache.invalidate(invalidArea)) {
        AViewContainerBase::markPixelDataInvalid(*area);
    }
}
