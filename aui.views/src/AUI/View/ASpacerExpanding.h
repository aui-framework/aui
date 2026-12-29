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

#include <AUI/Util/Declarative/Component.h>
#include "AView.h"
#include <AUI/Util/Declarative/Containers.h>

/**
 * @brief Expanding view which is useful in UI building.
 * @ingroup views_arrangement
 * @details
 * AExpandingSpacer is an expanding blank view which tries acquire space as much as possible.
 *
 * See [layout managers](layout-managers.md) for how expanding views share available space.
 * Copy the component to supply a different default for your UI kit.
 *
 * <!-- aui:component aui.views/src/AUI/View/ASpacerExpanding.h SpacerExpanding_component -->
 */
class API_AUI_VIEWS ASpacerExpanding : public AView {
public:
    ASpacerExpanding(int w = 4, int h = 4) { setExpanding({ w, h }); }
    virtual ~ASpacerExpanding() = default;

    bool consumesClick(const glm::ivec2& pos) override;
};

namespace declarative {
/**
 * @declarativeformof{ASpacerExpanding}
 */
struct SpacerExpanding: aui::ui_building::view<ASpacerExpanding> {
    SpacerExpanding() = default;
};
}   // namespace declarative

namespace aui {
/**
 * @brief Blank view that expands to fill the available space.
 */
/// [SpacerExpanding_component]
struct SpacerExpanding {
    ModifierArg modifier;

    static _<ASpacerExpanding> render(SpacerExpanding p) {
        auto view = _new<ASpacerExpanding>();
        std::move(p.modifier).bindTo(AUI_SLOT(view)::setModifier);
        return view;
    }
};
/// [SpacerExpanding_component]
}   // namespace aui
