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
#include "AAbstractTextField.h"
#include <AUI/Util/ADataBinding.h>

template <>
struct ADataBindingDefault<AAbstractTextField, AString> {
public:
    static auto property(const _<AAbstractTextField>& view) { return view->text(); }

    static void setup(const _<AAbstractTextField>& view) {}
    static auto getGetter() { return (ASignal<AString> AAbstractTextField::*) &AAbstractTextField::textChanging; }
    static auto getSetter() { return (void(AAbstractTextField::*)(const AString& t)) & AAbstractTextField::setText; }
};

namespace aui {
/// [BasicTextField_component]
struct BasicTextField {
    contract::In<Modifier> modifier;
    contract::In<AString> text = AString {};
    std::function<void(AString)> onTextChanged;
    bool password = false;
    ATextInputType textInputType = ATextInputType::DEFAULT;
    ATextInputActionIcon textInputActionIcon = ATextInputActionIcon::DEFAULT;

    static _<AAbstractTextField> render(BasicTextField p) {
        auto editor = _new<AAbstractTextField>();
        editor->setPasswordMode(p.password);
        editor->setTextInputType(p.textInputType);
        editor->setTextInputActionIcon(p.textInputActionIcon);
        std::move(p.text).bindTo(AUI_SLOT(editor)::setText);
        if (p.onTextChanged) {
            AObject::connect(editor->textChanging, AObject::GENERIC_OBSERVER, std::move(p.onTextChanged));
        }
        return withModifier(std::move(editor), std::move(p.modifier));
    }
};
/// [BasicTextField_component]

/**
 * @brief Editable field with text to receive a text input from the user.
 *
 * ![](imgs/views/ATextField.gif)
 *
 * @ingroup views_input
 * @details
 * Single-line text input. For multiple lines see [ATextArea].
 *
 * For composition use `aui::TextField`. Bind `text` to application state and update that state in
 * `onTextChanged`, which is called during user edits. Use the resulting view's `focus()` to place the
 * cursor after it has been added to the window.
 *
 * ++tab++ visits visible, enabled editors in tree order and wraps after the last editor. A frame around
 * a `BasicTextField` does not add a tab stop. The editor owns the selection, so copying selected text skips
 * any prefix or icon in the frame.
 *
 * ## Reading and writing the text
 *
 * `text()` is a property; it can be read, assigned, observed, and bound to other properties with `&&` (two-way) or
 * `connect`. Whenever you change it from code, the field is updated.
 *
 * <!-- aui:snippet examples/7guis/crud/src/main.cpp crud_form -->
 *
 * Two signals report changes:
 *
 * - `textChanging` is emitted on every typed or removed symbol. This is what `text().changed` of the property refers
 *   to, and the signal that data bindings listen to;
 * - `textChanged` is emitted when the user finishes editing (the field loses focus) and when the text is set with
 *   `setText`.
 *
 * ## Validation
 *
 * The field itself accepts any text; to validate, observe the text and style the field accordingly. The example below
 * parses the text as a date and paints the field red if parsing fails.
 *
 * <!-- aui:snippet examples/7guis/flight_booker/src/main.cpp date_field -->
 *
 * ## Other options
 *
 * - `setPasswordMode(true)` hides the typed symbols and disables copying;
 * - `setEditable(false)` makes the field read-only;
 * - `setMaxTextLength(...)` limits the length of the text;
 * - `setTextInputType(...)` and `setTextInputActionIcon(...)` hint the touchscreen keyboard;
 * - Call the view's `focus()` after adding it to a window.
 *
 * Clipboard operations are available as `copyToClipboard()`, `cutToClipboard()` and `pasteFromClipboard()`; see also
 * [AClipboard].
 *
 * ## Build a text field for your UI kit
 *
 * The editor owns the cursor, selection, text input and focus. `aui::BasicTextField` gives you that
 * editor without a border, background or padding. Put it inside a custom frame with a leading icon
 * or add your own modifier. The stock `aui::TextField` decorates the same editor in place so clicks
 * in the padding still reach the editor and `focus()` works on the returned view.
 *
 * <!-- aui:index_alias ATextField -->
 * <!-- aui:component aui.views/src/AUI/View/ATextField.h BasicTextField_component -->
 *
 * Copy this wrapper for your UI kit and replace the `.input-field` class with your own decoration.
 *
 * <!-- aui:component aui.views/src/AUI/View/ATextField.h TextField_component -->
 *
 * This project uses a rounded frame and a prefix that stays outside the editable text.
 * Clicking the prefix focuses the editor.
 *
 * <!-- aui:snippet examples/ui/design_system/TextField.h projectTextField -->
 */
/// [TextField_component]
struct TextField {
    contract::In<Modifier> modifier;
    contract::In<AString> text = AString {};
    std::function<void(AString)> onTextChanged;
    bool password = false;
    ATextInputType textInputType = ATextInputType::DEFAULT;
    ATextInputActionIcon textInputActionIcon = ATextInputActionIcon::DEFAULT;

    static _<AAbstractTextField> render(TextField p) {
        auto editor = makeView(BasicTextField {
            .modifier = std::move(p.modifier),
            .text = std::move(p.text),
            .onTextChanged = std::move(p.onTextChanged),
            .password = p.password,
            .textInputType = p.textInputType,
            .textInputActionIcon = p.textInputActionIcon,
        });
        editor->addAssName(".input-field");
        return editor;
    }
};
/// [TextField_component]
}   // namespace aui
