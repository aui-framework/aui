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
    mInfo.apply(*view);
}

namespace ass {
void FixedSize::apply(AView& view) const {
    view.setFixedSize({
        width ? width->getValuePx() : view.getFixedSize().x,
        height ? height->getValuePx() : view.getFixedSize().y
    });
}

Modifier operator|(Modifier thiz, FixedSize value) {
    thiz.then(value.modifierFields(), [value](AView& view) { value.apply(view); });
    return thiz;
}
}   // namespace ass
