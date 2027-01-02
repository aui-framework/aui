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

#include "FontRendering.h"
#include "AUI/Font/IFontView.h"
#include <AUI/Util/Declarative/Modifier.h>

namespace {
void applyFontRendering(AView* view, FontRendering value) {
    auto fontView = dynamic_cast<IFontView*>(view);
    if (!fontView) {
        return;
    }
#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN
    if (value == FontRendering::SUBPIXEL) {
        value = FontRendering::ANTIALIASING;
    }
#endif
    fontView->getFontStyle().fontRendering = value;
}
}   // namespace

void ass::legacy::Property<FontRendering>::applyFor(AView* view) {
    applyFontRendering(view, mInfo);
}

namespace ass {
Modifier operator|(Modifier thiz, FontRendering value) {
    thiz.then(detail::ModifierFields::FONT_RENDERING, [value](AView& view) { applyFontRendering(&view, value); });
    return thiz;
}
}   // namespace ass
