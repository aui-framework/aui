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
// Created by alex2 on 03.01.2021.
//

#include "FixedSize.h"


void ass::legacy::Property<ass::FixedSize>::applyFor(AView* view) {
    view->setFixedSize({
                               mInfo.width ? mInfo.width->getValuePx() : view->getFixedSize().x,
                               mInfo.height ? mInfo.height->getValuePx() : view->getFixedSize().y
    });
}

namespace ass {
Modifier operator|(Modifier thiz, FixedSize value) {
    using enum detail::ModifierFields::Field;
    const auto fields = detail::ModifierFields::axes(FIXED_WIDTH, FIXED_HEIGHT, value.width, value.height);
    thiz.then(fields, [value](AView& view) {
        view.setFixedSize({
            value.width ? value.width->getValuePx() : view.getFixedSize().x,
            value.height ? value.height->getValuePx() : view.getFixedSize().y
        });
    });
    return thiz;
}
}   // namespace ass
