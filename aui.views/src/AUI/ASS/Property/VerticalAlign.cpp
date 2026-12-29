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
// Created by alex2 on 07.01.2021.
//


#include <AUI/View/AAbstractLabel.h>
#include "VerticalAlign.h"
#include "AUI/View/AText.h"
#include "AUI/View/ATextArea.h"
#include "AUI/View/AAbstractTextField.h"

namespace {
void applyVerticalAlign(AView& view, VerticalAlign value) {
    if (auto label = dynamic_cast<AAbstractLabel*>(&view)) {
        label->setVerticalAlign(value);
        return;
    }
    if (auto text = dynamic_cast<AText*>(&view)) {
        text->setVerticalAlign(value);
        return;
    }
    if (auto textArea = dynamic_cast<ATextArea*>(&view)) {
        textArea->setVerticalAlign(value);
        return;
    }
    if (auto textField = dynamic_cast<AAbstractTextField*>(&view)) {
        textField->setVerticalAlign(value);
    }
}
}   // namespace

void ass::legacy::Property<VerticalAlign>::applyFor(AView* view) {
    applyVerticalAlign(*view, mInfo);
}

namespace ass {
Modifier operator|(Modifier thiz, VerticalAlign value) {
    thiz.then([value](AView& view) { applyVerticalAlign(view, value); });
    return thiz;
}
}   // namespace ass
