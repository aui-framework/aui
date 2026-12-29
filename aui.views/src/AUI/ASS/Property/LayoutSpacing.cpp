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

#include "LayoutSpacing.h"
#include <AUI/View/AViewContainer.h>


void ass::legacy::Property<ass::LayoutSpacing>::applyFor(AView* view) {
    auto container = dynamic_cast<AViewContainerBase*>(view);
    if (container) {
        if (const auto& l = container->getLayout()) {
            l->setSpacing(mInfo.spacing);
        }
    }
}

namespace ass {
Modifier operator|(Modifier thiz, LayoutSpacing value) {
    thiz.then(detail::ModifierFields::LAYOUT_SPACING, [value](AView& view) {
        auto container = dynamic_cast<AViewContainerBase*>(&view);
        if (container) {
            if (const auto& l = container->getLayout()) {
                l->setSpacing(value.spacing);
            }
        }
    });
    return thiz;
}
}   // namespace ass