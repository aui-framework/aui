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

void ass::legacy::Property<FontRendering>::applyFor(AView* view){
    auto fontView = dynamic_cast<IFontView*>(view);
    if (!fontView) {
        return;
    }
    fontView->getFontStyle().fontRendering = mInfo;
#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN
    if (fontView->getFontStyle().fontRendering == FontRendering::SUBPIXEL) {
        fontView->getFontStyle().fontRendering = FontRendering::ANTIALIASING;
    }
#endif
}

namespace ass {
Modifier operator|(Modifier thiz, FontRendering value) {
    thiz.then(detail::ModifierFields::FONT_RENDERING, [value](AView& view) {
        auto fontView = dynamic_cast<IFontView*>(&view);
        if (!fontView) {
            return;
        }
        fontView->getFontStyle().fontRendering = value;
#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN
        if (fontView->getFontStyle().fontRendering == FontRendering::SUBPIXEL) {
            fontView->getFontStyle().fontRendering = FontRendering::ANTIALIASING;
        }
#endif
    });
    return thiz;
}
}   // namespace ass
