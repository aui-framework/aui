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

#include "FontFamily.h"
#include "AUI/Font/IFontView.h"
#include <AUI/Platform/AFontManager.h>

namespace {
void applyFontFamily(AView* view, const ass::FontFamily& value) {
    if (auto* text = dynamic_cast<IFontView*>(view)) {
        auto& manager = AFontManager::inst();
        auto family = manager.getFontFamily(value.family);
        auto font = family ? family->getEither() : nullptr;
        text->getFontStyle().font = font ? std::move(font) : manager.getDefaultFont();
    }
}
}   // namespace

void ass::legacy::Property<ass::FontFamily>::applyFor(AView* view) {
    applyFontFamily(view, mInfo);
}

namespace ass {
Modifier operator|(Modifier thiz, FontFamily value) {
    thiz.then(detail::ModifierFields::FONT, [value](AView& view) { applyFontFamily(&view, value); });
    return thiz;
}
}   // namespace ass
