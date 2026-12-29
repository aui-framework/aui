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

#include "CustomProperty.h"

void ass::legacy::Property<ass::CustomProperty>::applyFor(AView* view) {
    AUI_NULLSAFE(mInfo.onApplyFor)(view);
}

namespace ass {
Modifier operator|(Modifier thiz, CustomProperty value) {
    thiz.then([value](AView& view) {
        AUI_NULLSAFE(value.onApplyFor)(&view);
    });
    return thiz;
}
}   // namespace ass

