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
// Created by alex2772 on 1/3/21.
//

#include "Overflow.h"


void ass::legacy::Property<AOverflow>::applyFor(AView* view) {
    view->setOverflow(mInfo);
}


void ass::legacy::Property<AOverflowMask>::applyFor(AView* view) {
    view->setOverflowMask(mInfo);
}

namespace ass {
Modifier operator|(Modifier thiz, AOverflow value) {
    thiz.then(detail::ModifierFields::VIEW_OVERFLOW, [value](AView& view) {
        view.setOverflow(value);
    });
    return thiz;
}
}   // namespace ass

namespace ass {
Modifier operator|(Modifier thiz, AOverflowMask value) {
    thiz.then(detail::ModifierFields::OVERFLOW_MASK, [value](AView& view) {
        view.setOverflowMask(value);
    });
    return thiz;
}
}   // namespace ass