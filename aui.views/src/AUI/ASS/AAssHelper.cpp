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

#include "AAssHelper.h"
#include <AUI/ASS/AStylesheet.h>
#include <AUI/View/AViewContainerBase.h>

_<AAssHelper> AAssHelper::resolve(AView& view, const std::shared_ptr<const ass::PropertyListRecursive>& custom) {
    _<AAssHelper> helper;
    if (custom) {
        helper = _new<AAssHelper>();
        helper->mCustom = custom;
        auto connectConditions = [&](auto& visit, const ass::PropertyListRecursive& list) -> void {
            for (const auto& condition : list.conditionalPropertyLists()) {
                condition.selector.setupConnections(&view, helper);
                visit(visit, condition.list);
            }
        };
        connectConditions(connectConditions, *custom);
    }
    auto collect = [&](const AStylesheet& sheet) {
        for (const auto& rule : sheet.getRules()) {
            if (rule.getSelector().isPossiblyApplicable(&view)) {
                if (!helper) {
                    helper = _new<AAssHelper>();
                }
                helper->mPossiblyApplicableRules << rule;
                rule.getSelector().setupConnections(&view, helper);
            }
        }
    };
    collect(AStylesheet::global());
    // Parent stylesheets precede more specific rules on the child.
    auto ancestors = [&](auto& visit, AView& current) -> void {
        if (auto parent = current.getParent()) {
            visit(visit, *parent);
        }
        if (const auto& sheet = current.extraStylesheet()) {
            collect(*sheet);
        }
    };
    ancestors(ancestors, view);
    if (helper) {
        connect(view.customCssPropertyChanged, helper, &AAssHelper::onInvalidateStateAss);
        connect(helper->invalidateStateAss, &view, &AView::invalidateStateStyles);
    }
    return helper;
}

void AAssHelper::applyRules(AView& view) {
    for (const auto& rule : mPossiblyApplicableRules) {
        if (rule.getSelector().isStateApplicable(&view)) {
            apply(view, rule);
        }
    }
    if (mCustom) {
        apply(view, *mCustom);
    }
}

void AAssHelper::apply(AView& view, const ass::PropertyList& list) {
    for (const auto& property : list.declarations()) {
        const auto slot = property->getPropertySlot();
        if (slot != ass::legacy::PropertySlot::NONE) {
            mDrawing[int(slot)] = property->isNone() ? nullptr : property.get();
        }
        if (view.getAssHelper().get() != this) {
            return;
        }
        property->applyFor(&view);
    }
}

void AAssHelper::apply(AView& view, const ass::PropertyListRecursive& list) {
    apply(view, static_cast<const ass::PropertyList&>(list));
    for (const auto& condition : list.conditionalPropertyLists()) {
        if (condition.selector.isStateApplicable(&view)) {
            apply(view, condition.list);
        }
    }
}

void AAssHelper::extendDamage(ARect<int>& rect) const {
    for (auto property : mDrawing) {
        AUI_NULLSAFE(property)->updateInvalidPixelRect(rect);
    }
}

void AAssHelper::draw(AView& view, const ARenderContext& ctx, Slot first, Slot last) const {
    for (int i = int(first); i <= int(last); ++i) {
        if (auto property = mDrawing[i]) {
            if (view.getAssHelper().get() != this) {
                return;
            }
            property->renderFor(&view, ctx);
        }
    }
}

void AAssHelper::drawBeforeMask(AView& view, const ARenderContext& ctx) const {
    draw(view, ctx, Slot::TRANSFORM_OFFSET, Slot::SHADOW);
}

void AAssHelper::drawBackdrop(AView& view, const ARenderContext& ctx) {
    imageRendering = ImageRendering::SMOOTH;
    draw(view, ctx, Slot::RENDER_OVERFLOW, Slot::BACKDROP);
}

void AAssHelper::drawBackground(AView& view, const ARenderContext& ctx, bool hasFill) const {
    draw(view, ctx, hasFill ? Slot::BACKGROUND_IMAGE : Slot::BACKGROUND_SOLID, Slot::BACKGROUND_IMAGE);
    draw(view, ctx, Slot::BORDER, Slot::TEXT_SHADOW);
}

void AAssHelper::drawEffect(AView& view, const ARenderContext& ctx) const {
    draw(view, ctx, Slot::BACKGROUND_EFFECT, Slot::BACKGROUND_EFFECT);
}
