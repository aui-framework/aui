/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "ITextEngine.h"
#include <AUI/Render/ARender/Text/FreeTypeText.h>

namespace {
aui::ITextEngine* gCurrent = nullptr;
}

aui::ITextEngine& aui::ITextEngine::current() {
    if (gCurrent) {
        return *gCurrent;
    }
    static FreeTypeTextEngine freeType;
    return freeType;
}

void aui::ITextEngine::setCurrent(ITextEngine* engine) { gCurrent = engine; }
