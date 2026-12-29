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


#include "AViewContainer.h"
#include <AUI/Util/Declarative/Containers.h>

/**
 * @brief A titled frame
 *
 * ![](imgs/views/AGroupBox.png)
 *
 * @ingroup views_containment
 * @details
 * Group box provides a frame and a customizable title on top.
 *
 * If the title is a checkbox then it's checked state used to enable/disable the elements of this group box.
 *
 * The standard frame leaves a gap behind the title.
 *
 * ## Build a group box for your UI kit
 *
 * Copy the component when you need different title or content behavior. The underlying view handles clipping
 * the frame around the title.
 *
 * <!-- aui:component aui.views/src/AUI/View/AGroupBox.h GroupBox_component -->
 */
class API_AUI_VIEWS AGroupBox: public AViewContainerBase {
public:
    AGroupBox(_<AView> titleView, _<AView> contentView);

    void applyGeometryToChildren() override;

private:
    _<AView> mTitle;
    _<AView> mContent;
    _<AView> mFrame;

    void updateCheckboxState(bool checked);
};



namespace declarative {
    /**
     * @declarativeformof{AGroupBox}
     */
    struct GroupBox: aui::ui_building::view<AGroupBox> {
        GroupBox(_<AView> titleView, _<AView> contentView): aui::ui_building::view<AGroupBox>(std::move(titleView), std::move(contentView)) {}
    };
}

namespace aui {
/**
 * @brief A frame with a title view and a block of children.
 */
/// [GroupBox_component]
struct GroupBox {
    ModifierArg modifier;
    _<AView> title;

    static _<AGroupBox> render(GroupBox p, Children content = {}) {
        auto view = _new<AGroupBox>(p.title ? std::move(p.title) : _new<AView>(), singleContent(std::move(content)));
        std::move(p.modifier).bindTo(AUI_SLOT(view)::setModifier);
        return view;
    }
};
/// [GroupBox_component]
}   // namespace aui
