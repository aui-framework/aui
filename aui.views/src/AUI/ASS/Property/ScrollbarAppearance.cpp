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
// Created by dervisdev on 1/26/2023.
//

#include "ScrollbarAppearance.h"
#include <AUI/View/AScrollArea.h>

void ass::legacy::Property<ass::ScrollbarAppearance>::applyFor(AView* view) {
    aui::detail::setScrollAreaScrollbarAppearance(*view, mInfo);
}

namespace ass {
Modifier operator|(Modifier thiz, ScrollbarAppearance value) {
    thiz.then([value](AView& view) {
        aui::detail::setScrollAreaScrollbarAppearance(view, value);
    });
    return thiz;
}
}   // namespace ass
