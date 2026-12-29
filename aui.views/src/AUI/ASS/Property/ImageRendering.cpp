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
#include "ImageRendering.h"
#include "IProperty.h"
#include <AUI/ASS/AAssHelper.h>



void ass::legacy::Property<ImageRendering>::renderFor(AView* view, const ARenderContext& ctx) {
    if (view->getAssHelper() == nullptr) {
        return;
    }
    view->getAssHelper()->state.imageRendering = mInfo;
}

ass::legacy::PropertySlot ass::legacy::Property<ImageRendering>::getPropertySlot() const {
    return ass::legacy::PropertySlot::IMAGE_RENDERING;
}



namespace ass {
Modifier operator|(Modifier thiz, ImageRendering value) {
    thiz.renderBehind([value = std::move(value)](ass::Modifier::RenderCtx ctx) {
        if (ctx.view && ctx.view->getAssHelper()) {
            ctx.view->getAssHelper()->state.imageRendering = value;
        }
    });
    return thiz;
}
}   // namespace ass
