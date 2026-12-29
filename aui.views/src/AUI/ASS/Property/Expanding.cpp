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

#include "Expanding.h"


void ass::legacy::Property<ass::Expanding>::applyFor(AView* view) {
    view->setExpanding({
                               mInfo.expandingX.orDefault(view->getExpandingHorizontal()),
                               mInfo.expandingY.orDefault(view->getExpandingVertical()),
    });
}

namespace ass {
Modifier operator|(Modifier thiz, Expanding value) {
    using enum detail::ModifierFields::Field;
    const auto fields = detail::ModifierFields::axes(EXPANDING_X, EXPANDING_Y, value.expandingX, value.expandingY);
    thiz.then(fields, [value](AView& view) {
        view.setExpanding({
            value.expandingX.orDefault(view.getExpandingHorizontal()),
            value.expandingY.orDefault(view.getExpandingVertical()),
        });
    });
    return thiz;
}
}   // namespace ass
