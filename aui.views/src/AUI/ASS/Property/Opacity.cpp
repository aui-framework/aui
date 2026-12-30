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
#include "Opacity.h"
#include "IProperty.h"



void ass::legacy::Property<ass::Opacity>::applyFor(AView* view) {
    mInfo.apply(*view);
}

namespace ass {
void Opacity::apply(AView& view) const {
    view.setOpacity(opacity);
}

Modifier operator|(Modifier thiz, Opacity value) {
    thiz.then(value.modifierFields(), [value](AView& view) { value.apply(view); });
    return thiz;
}
}   // namespace ass

