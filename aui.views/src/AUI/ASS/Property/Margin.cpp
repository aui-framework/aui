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

#include "Margin.h"

void ass::legacy::Property<ass::Margin>::applyFor(AView* view) {
    auto margin = view->getMargin();

    mInfo.left.bindTo(margin.left);
    mInfo.top.bindTo(margin.top);
    mInfo.right.bindTo(margin.right);
    mInfo.bottom.bindTo(margin.bottom);

    view->setMargin(margin);
}

void ass::legacy::Property<ass::Margin>::updateInvalidPixelRect(ARect<int>& invalidRect) const {
    invalidRect.p1.x -= mInfo.left.orDefault(0).getValuePx();
    invalidRect.p1.y -= mInfo.top.orDefault(0).getValuePx();
    invalidRect.p2.x -= mInfo.right.orDefault(0).getValuePx();
    invalidRect.p2.y -= mInfo.bottom.orDefault(0).getValuePx();
}

namespace ass {
Modifier operator|(Modifier thiz, Margin value) {
    thiz.then(detail::ModifierFields::margin(value), [value](AView& view) {
        auto margin = view.getMargin();
        value.left.bindTo(margin.left);
        value.top.bindTo(margin.top);
        value.right.bindTo(margin.right);
        value.bottom.bindTo(margin.bottom);
        view.setMargin(margin);
    });
    return thiz;
}
}   // namespace ass
