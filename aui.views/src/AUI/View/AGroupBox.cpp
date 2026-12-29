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
// Created by Alex2772 on 7/14/2022.
//

#include "AGroupBox.h"
#include "AUI/Util/UIBuildingHelpers.h"
#include "ACheckBox.h"

namespace {
    class Inner: public AViewContainerBase {
    friend class AGroupBox;
    public:
        Inner(_<AView> title, const _<AViewContainer>& contents) : mTitle(std::move(title)) {
            setContents(contents);
        }

        void drawStencilMask(ARenderContext ctx) override {
            AView::drawStencilMask(ctx);

            RenderHints::PushMatrix transform(ctx.render);
            auto d = mTitle->getPositionInWindow() - getPositionInWindow();
            AUI_REPEAT(2) { // render twice to definitely avoid stencil issues
                ctx.render.rectangle(ASolidBrush{},
                                     d,
                                     mTitle->getSize());
            }
        }

    private:
        _<AView> mTitle;
    };
}

AGroupBox::AGroupBox(_<AView> titleView, _<AView> contentView):
    mTitle(std::move(titleView)),
    mContent(std::move(contentView)) {


    setLayout(std::make_unique<AVerticalLayout>());

    using namespace aui;
    using namespace ass;
    auto title = (Horizontal {} += { mTitle }) << ".agroupbox-title";
    // The mask clips children. Keep the frame background in a child container.
    mContent->setExpanding();
    auto frameBackground = Vertical { .modifier = Expanding {} } += {
        mContent,
    };
    frameBackground->addAssName(".agroupbox-inner");
    auto frame = Vertical {} += {
        std::move(frameBackground),
    };
    mFrame = _new<Inner>(mTitle, frame);
    mFrame->setModifier(Modifier {} | Expanding {} | AOverflow::HIDDEN);
    setContents(
        Vertical {} += {
          std::move(title),
          mFrame,
        });

    if (auto asCheckbox = _cast<ACheckBox>(mTitle)) {
        connect(asCheckbox->checked(), me::updateCheckboxState);
    } else if (auto asCheckbox = _cast<ACheckBox::Box>(mTitle)) {
        connect(asCheckbox->checked, me::updateCheckboxState);
    }
}

void AGroupBox::applyGeometryToChildren() {
    AViewContainerBase::applyGeometryToChildren();
}

void AGroupBox::updateCheckboxState(bool checked) {
    mFrame->setEnabled(checked);
}
