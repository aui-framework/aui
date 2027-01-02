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
// Created by alex2 on 01.01.2021.
//

#pragma once

#include <AUI/Common/AObject.h>
#include <AUI/Common/ASignal.h>
#include <AUI/Common/AVector.h>
#include <array>
#include <memory>

#include "Property/BackgroundCropping.h"
#include "Property/BackgroundImage.h"
#include "Rule.h"

class IDrawable;
namespace ass {
struct PropertyListRecursive;
}

/**
 * @brief Cached stylesheet rules and drawing state for a styled view.
 */
class AAssHelper: public AObject {
    friend class AView;

private:
    AVector<ass::Rule> mPossiblyApplicableRules;

public:
    void onInvalidateStateAss() {
        emit invalidateStateAss();
    }

    [[nodiscard]]
    const AVector<ass::Rule>& getPossiblyApplicableRules() const {
        return mPossiblyApplicableRules;
    }

    struct Background {
        ass::BackgroundImage source;
        ass::BackgroundCropping cropping;
        AOptional<_<IDrawable>> drawable;
    };

    Background& background() {
        if (!mBackground) {
            mBackground = std::make_unique<Background>();
        }
        return *mBackground;
    }

    ImageRendering imageRendering = ImageRendering::SMOOTH;

private:
    // Keep declarations alive if a callback replaces its own style while drawing or applying it.
    std::shared_ptr<const ass::PropertyListRecursive> mCustom;
    static _<AAssHelper> resolve(AView& view, const std::shared_ptr<const ass::PropertyListRecursive>& custom);
    void extendDamage(ARect<int>& rect) const;
    void drawBeforeMask(AView& view, const ARenderContext& ctx) const;
    void drawBackdrop(AView& view, const ARenderContext& ctx);
    void drawBackground(AView& view, const ARenderContext& ctx, bool hasFill) const;
    void drawEffect(AView& view, const ARenderContext& ctx) const;

    using Slot = ass::legacy::PropertySlot;
    void draw(AView& view, const ARenderContext& ctx, Slot first, Slot last) const;
    void applyRules(AView& view);
    void apply(AView& view, const ass::PropertyList& list);
    void apply(AView& view, const ass::PropertyListRecursive& list);

    void resetDrawing() {
        mDrawing.fill(nullptr);
        mBackground.reset();
    }

    std::array<ass::legacy::IPropertyBase*, int(ass::legacy::PropertySlot::COUNT)> mDrawing {};
    std::unique_ptr<Background> mBackground;

signals:
    emits<> invalidateStateAss;
};
