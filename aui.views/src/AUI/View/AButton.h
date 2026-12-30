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

#include <AUI/Util/Declarative/Containers.h>

namespace aui {
/** Create a transparent, clickable container. A default surface also handles Enter in its host window. */
API_AUI_VIEWS _<AViewContainer> buttonSurface(bool isDefault = false);

[[nodiscard]] API_AUI_VIEWS bool isButtonSurface(const AView& view) noexcept;

/**
 * ---
 * title: Button
 * icon: material/button-pointer
 * ---
 *
 * @brief Button with text, which can be pushed to make some action.
 *
 * ![](imgs/views/AButton.png)
 *
 * @ingroup views_actions
 * @details
 * ## Build your own Button
 *
 * Start with `aui::Button`. Copy this implementation into your UI kit when you need project-specific
 * attributes or behavior. Change the namespace and keep using the other AUI components alongside it.
 *
 * <!-- aui:component aui.views/src/AUI/View/AButton.h Button_component -->
 *
 * This version adds a gradient, hover feedback and a ripple on press.
 *
 * <!-- aui:snippet examples/ui/design_system/Button.h projectButton -->
 *
 * <!-- aui:snippet examples/ui/design_system/src/main.cpp projectButtonUse -->
 *
 * Use `aui::buttonSurface()` for an unstyled hit target. It receives clicks over the whole rectangle,
 * including transparent padding. Pass `true` for a default button activated by ++enter++ in its window.
 * The `.button` and `.default-button` classes below select AUI's visuals. Replace them with your own
 * modifier chain when building a project-specific button.
 *
 * ## Keyboard behavior
 *
 * ++tab++ moves between visible, enabled text editors. A button surface does not insert a tab stop.
 * Set `.isDefault = true` on one button to handle ++enter++ while the button is attached, visible and enabled.
 * Setting the `.default-button` style class alone changes the appearance without installing a keyboard shortcut.
 *
 * <!-- aui:index_alias AButton -->
 *
 * ## Button with a lambda handler
 *
 * This button executes the lambda upon click.
 *
 * <!-- aui:snippet examples/ui/button1/src/main.cpp AButton_example -->
 *
 * ![](imgs/Screenshot_20250715_091801.png)
 *
 * ## Default button
 *
 * Button can be made default. In such case, it is colored to user's accent color, making it stand out. Also, when the
 * user presses ++enter++, the button is pushed automatically.
 *
 * <!-- aui:snippet examples/ui/button_default/src/main.cpp AButton_example -->
 *
 * ![](imgs/Screenshot_20250719_130434.png).
 *
 * ## Button with icon
 *
 * While buttons typically display text, they are actually flexible containers that can hold any view component. This
 * means you can place various UI elements inside a button, such as images, icons, custom layouts, or combinations of
 * different views.
 *
 * See [aui-assets] for more information on how to put icons in your application.
 *
 * <!-- aui:snippet examples/ui/button_icon/src/main.cpp AButton_example -->
 *
 * ![](imgs/Screenshot_20250719_130034.png)
 *
 * ## Styling a button
 *
 * AUI's button rules use these selectors:
 *
 * <!-- aui:snippet aui.views/src/AUI/ASS/AStylesheet.cpp AButton -->
 */
/// [Button_component]
struct Button {
    contract::In<Modifier> modifier;
    std::function<void()> onClick;
    bool isDefault = false;

    static _<AViewContainer> render(Button p, Children content = {}) {
        auto button = buttonSurface(p.isDefault);
        button->addAssName(".button");
        if (p.isDefault) {
            button->addAssName(".default-button");
        }
        if (p.onClick) {
            AObject::connect(button->clicked, AObject::GENERIC_OBSERVER, std::move(p.onClick));
        }
        if (!content.empty()) {
            button->setContents(Centered {} += {
                singleContent(std::move(content)),
            });
        }
        return withModifier(std::move(button), std::move(p.modifier));
    }
};
/// [Button_component]
}   // namespace aui
