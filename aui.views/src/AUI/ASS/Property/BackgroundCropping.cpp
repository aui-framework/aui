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
// Created by alex2 on 29.12.2020.
//

#include <AUI/Render/RenderHints.h>
#include "BackgroundCropping.h"
#include "IProperty.h"
#include <AUI/ASS/AAssHelper.h>



void ass::legacy::Property<ass::BackgroundCropping>::applyFor(AView* view) {
    view->getAssHelper()->background().cropping = mInfo;
}

namespace ass {
Modifier operator|(Modifier thiz, BackgroundCropping value) {
    thiz.then([value](AView& view) {
        if (auto& helper = view.getAssHelper()) {
            helper->background().cropping = value;
        }
    });
    return thiz;
}
}   // namespace ass

