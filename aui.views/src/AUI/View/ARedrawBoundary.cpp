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
#include "impl/RedrawCache.h"

namespace {
class RedrawBoundaryView : public AViewContainerBase {
public:
    explicit RedrawBoundaryView(_<AView> contents)
      : mContents(std::move(contents))
      , mRedrawCache(*this, [this](ARenderContext ctx) { AViewContainerBase::render(ctx); }) {
        addAssName("RedrawBoundary");
        mRedrawCache.setEnabled(true);
        if (mContents) {
            addView(mContents);
        }
    }

    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        if (!mContents) {
            return { constraints.minInline, constraints.minBlock };
        }
        return mContents->measure(constraints);
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override {
        if (!mContents) {
            return {};
        }
        return mContents->computeMinMaxAxis(height);
    }

    void onLayout(glm::ivec2 size) override {
        if (mContents) {
            mContents->layout({ 0, 0 }, size);
        }
    }

    void render(ARenderContext ctx) override {
        mRedrawCache.render(ctx);
        mRedrawRequested = false;
    }

    void markPixelDataInvalid(ARect<int> invalidArea) override {
        if (auto area = mRedrawCache.invalidate(invalidArea)) {
            AViewContainerBase::markPixelDataInvalid(*area);
        }
    }

private:
    _<AView> mContents;
    aui::view::impl::RedrawCache mRedrawCache;
};
}   // namespace

_<AView> declarative::RedrawBoundary::operator()() { return _new<RedrawBoundaryView>(std::move(content)); }
