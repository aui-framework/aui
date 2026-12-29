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

#pragma once

#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/Overflow.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/View/ACheckBox.h>

namespace aui {
/** A container that cuts the title's rectangle out of its children's clipping mask. */
API_AUI_VIEWS _<AViewContainer> groupBoxFrame(_<AView> title);

/**
 * ---
 * title: Group box
 * ---
 *
 * @brief A titled frame around related controls.
 * @ingroup views_containment
 * @details
 * ![](imgs/views/AGroupBox.png)
 *
 * Use a label for a static title. A check box title enables or disables the contents while the title
 * itself remains interactive.
 *
 * <!-- aui:snippet aui.views/tests/AGroupBoxTest.cpp checkBoxTitle -->
 *
 * ## Build a group box for your UI kit
 *
 * Copy this component to change the title, layout or behavior. The frame clips its children around
 * the title, so put the border on the inner view. Keep the title outside that frame.
 *
 * <!-- aui:index_alias AGroupBox -->
 * <!-- aui:component aui.views/src/AUI/View/AGroupBox.h GroupBox_component -->
 */
/// [GroupBox_component]
struct GroupBox {
    contract::In<Modifier> modifier;
    _<AView> title;

    static _<AViewContainer> render(GroupBox p, Children content = {}) {
        auto title = p.title ? std::move(p.title) : _new<AView>();
        auto heading = Horizontal {} += {
            title,
        };
        heading->addAssName(".agroupbox-title");

        auto body = singleContent(std::move(content));
        body->setExpanding();
        auto inner = Vertical { .modifier = ass::Expanding {} } += {
            std::move(body),
        };
        inner->addAssName(".agroupbox-inner");
        auto frame = groupBoxFrame(title);
        frame->setContents(Vertical {} += {
            std::move(inner),
        });
        frame->setModifier(Modifier {} | ass::Expanding {} | AOverflow::HIDDEN);
        if (auto checkbox = _cast<ACheckBox>(title)) {
            AObject::connect(checkbox->checked(), AUI_SLOT(frame)::setEnabled);
        } else if (auto box = _cast<ACheckBox::Box>(title)) {
            AObject::connect(box->checked, AUI_SLOT(frame)::setEnabled);
        }

        auto group = Vertical { .modifier = std::move(p.modifier) } += {
            std::move(heading),
            std::move(frame),
        };
        group->addAssName(".agroupbox");
        return group;
    }
};
/// [GroupBox_component]
}   // namespace aui
