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

#include "ContactDetailsView.h"
#include "AUI/View/ATextField.h"
#include "common.h"
#include "AUI/Platform/AMessageBox.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/AButton.h>
#include <AUI/View/AScrollArea.h>
#include <AUI/View/ATextArea.h>

using namespace ass;
using namespace aui;

static constexpr auto EDITOR_CONTENT_MAX_WIDTH = 400_dp;

namespace {
_<AView> profilePhoto(const _<Contact>& contact) {
    return Centered {
        .modifier = Modifier {} | FixedSize { 64_dp } | BorderRadius { 32_dp } |
                    BackgroundGradient { AColor::GRAY.lighter(0.5f), AColor::GRAY, 163_deg },
    } += {
        Label {
            .modifier = Modifier {} | Opacity { 0.5f } | FontSize { 32_dp },
            .text =
                AUI_REACT(contact->displayName->empty() ? "?" : AString(1, contact->displayName->first()).uppercase()),
        },
    };
}

template <typename T>
_<AView> viewer(AProperty<T>& property) {
    return Label { .text = AUI_REACT("{}"_format(*property)) };
}

template <typename T>
_<AView> editor(AProperty<T>& property);

template <>
_<AView> editor(AProperty<AString>& property) {
    return _new<ATextField>() && property;
}
}   // namespace

template <typename T>
_<AView> ContactDetailsView::presentation(AProperty<T>& property) {
    if (mEditorMode) {
        return editor(property) << ".row-value";
    }
    return viewer(property) << ".row-value";
}

ContactDetailsView::ContactDetailsView(_<Contact> contact) : mContact(std::move(contact)) {
    mOriginalContact = mContact;
    setExtraStylesheet(AStylesheet {
        {
            c(".row-value"),
            Expanding(1, 0),
        },
    });
    connect(mEditorMode, [this] {
        auto profile = Horizontal { .modifier = Modifier {} | Margin { 8_dp, {} } | LayoutSpacing { 4_dp } } += {
            profilePhoto(mContact),
            Centered { .modifier = Expanding {} } +=
            {
                presentation(mContact->displayName) AUI_OVERRIDE_STYLE { FontSize { 12_pt } },
            },
        };
        auto note =
            Horizontal {
                .modifier = Modifier {} | Expanding {} | MinSize { {}, 100_dp } | LayoutSpacing { 4_dp },
            } += {
                Vertical {} +=
                {
                    Label {
                        .modifier = Modifier {} | FixedSize { 100_dp, {} } | Opacity { 0.5f } | ATextAlign::RIGHT,
                        .text = "Note",
                    },
                },
                _new<ATextArea>() && mContact->note,
            };
        auto fields =
            Vertical {
                .modifier = Modifier {} | Expanding {} | MaxSize { EDITOR_CONTENT_MAX_WIDTH, {} } | Padding { 8_dp } |
                            LayoutSpacing { 4_dp },
            } += {
                profile,
                row("Phone", mContact->phone),
                row("Address", mContact->address),
                row("Email", mContact->email),
                row("Homepage", mContact->homepage),
                note,
            };
        auto actions =
            Horizontal {
                .modifier = Modifier {} | Expanding {} | MaxSize { EDITOR_CONTENT_MAX_WIDTH, {} } | Padding { 4_dp } |
                            LayoutSpacing { 4_dp },
            } += {
                SpacerExpanding {},
                Button { .onClick = [this] { drop(); } } +=
                {
                    Label { .text = mEditorMode ? "Discard" : "Delete" },
                },
                Button { .onClick = [this] { toggleEdit(); } } +=
                {
                    Label { .text = mEditorMode ? "Done" : "Edit" },
                },
            };
        setContents(
            Vertical {} += {
                ScrollArea {} +=
                {
                    Centered {} +=
                    {
                        fields,
                    },
                },
                Centered {} +=
                {
                    actions,
                },
            });
    });
}

void ContactDetailsView::drop() {
    if (!mEditorMode) {
        // delete
        emit deleteAction;
        return;
    }

    // discard
    if (AMessageBox::show(
            dynamic_cast<AWindow*>(ASurface::current()), "Do you really want to discard?",
            "This action is irreversible!", AMessageBox::Icon::NONE, AMessageBox::Button::YES_NO) !=
        AMessageBox::ResultButton::YES) {
        return;
    }
    mContact = mOriginalContact;
    mEditorMode = false;
}

void ContactDetailsView::toggleEdit() {
    if (mEditorMode) {
        // done
        *mOriginalContact = std::move(*mContact);
        mContact = mOriginalContact;
    } else {
        // edit
        mContact = _new<Contact>(*mOriginalContact);
    }
    mEditorMode = !mEditorMode;
}

template <typename T>
_<AView> ContactDetailsView::row(AString title, AProperty<T>& property) {
    if (!mEditorMode) {
        if (property == T {}) {
            return nullptr;
        }
    }
    return Vertical { .modifier = LayoutSpacing(4_dp) } += {
        Horizontal { .modifier = LayoutSpacing { 4_dp } } +=
        {
            Label {
                .modifier = Modifier {} | FixedSize { 100_dp, {} } | Opacity { 0.5f } | ATextAlign::RIGHT,
                .text = std::move(title),
            },
            presentation(property),
        },
        common_views::divider(),
    };
}
