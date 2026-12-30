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
// Created by alex2 on 22.05.2026.
//

#include "Enabled.h"
#include "AUI/View/AView.h"

void ass::legacy::Property<ass::Enabled>::applyFor(AView* view) {
    view->setEnabled(mInfo.enabled);
}

namespace ass {
Modifier operator|(Modifier thiz, Enabled value) {
    thiz.then(detail::ModifierFields::ENABLED, [value](AView& view) {
        view.setEnabled(value.enabled);
    });
    return thiz;
}
}   // namespace ass
