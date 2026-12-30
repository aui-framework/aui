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

#include "AGroupBox.h"
#include <AUI/Render/RenderHints.h>

namespace {
class Inner final : public AViewContainer {
public:
    explicit Inner(_<AView> title) : mTitle(std::move(title)) {}

    void drawStencilMask(ARenderContext ctx) override {
        AView::drawStencilMask(ctx);
        RenderHints::PushMatrix transform(ctx.render);
        const auto offset = mTitle->getPositionInWindow() - getPositionInWindow();
        // Keep the overlap outside the frame's stencil level on both push and pop.
        AUI_REPEAT(2) {
            ctx.render.rectangle(ASolidBrush {}, offset, mTitle->getSize());
        }
    }

private:
    _<AView> mTitle;
};
}   // namespace

_<AViewContainer> aui::groupBoxFrame(_<AView> title) { return _new<Inner>(std::move(title)); }
