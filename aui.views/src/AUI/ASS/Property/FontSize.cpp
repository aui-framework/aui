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
// Created by alex2 on 01.01.2021.
//

#include "FontSize.h"
#include "AUI/Font/IFontView.h"


void ass::legacy::Property<ass::FontSize>::applyFor(AView* view) {
    AUI_NULLSAFE(dynamic_cast<IFontView*>(view))->getFontStyle().size = mInfo.size.getValuePx();
}

namespace ass {
Modifier operator|(Modifier thiz, FontSize value) {
    thiz.then(detail::ModifierFields::FONT_SIZE, [value](AView& view) {
        AUI_NULLSAFE(dynamic_cast<IFontView*>(&view))->getFontStyle().size = value.size.getValuePx();
    });
    return thiz;
}

Modifier operator|(Modifier thiz, LetterSpacing value) {
    thiz.then(detail::ModifierFields::LETTER_SPACING, [value](AView& view) {
        AUI_NULLSAFE(dynamic_cast<IFontView*>(&view))->getFontStyle().letterSpacing = value.spacing.getValuePx();
    });
    return thiz;
}
}   // namespace ass
