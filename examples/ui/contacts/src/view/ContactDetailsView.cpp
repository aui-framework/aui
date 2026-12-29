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
#include <AUI/ASS/Property/BackgroundGradientV2.h>
#include <AUI/Layout/AStackedLayout.h>
#include <AUI/View/AForEachUI.h>
#include <range/v3/view/single.hpp>
#include <range/v3/view/const.hpp>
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
Modifier editorStyle(AMetric padding) {
    return Modifier {} | Expanding {} | MaxSize { EDITOR_CONTENT_MAX_WIDTH, {} } | Padding { padding }
           | LayoutSpacing { 4_dp };
}

_<AView> profilePhoto(const _<Contact>& contact) {
    const auto background = BackgroundGradientV2 {
        .gradient = ALinearGradientBrush {
            .colors = {
                { 0.f, AColor::GRAY.lighter(0.5f) },
                { 1.f, AColor::GRAY },
            },
            .rotation = 163_deg,
        },
        .shape = AShapeRoundedRectangle { 32_dp },
    };
    auto initial = [](const AString& name) {
        return name.empty() ? "?" : AString(1, name.first()).uppercase();
    };
    return Centered {
        .modifier = Modifier {} | FixedSize { 64_dp } | background,
    } += {
        Label {
            .modifier = Modifier {} | Opacity { 0.5f } | FontSize { 32_dp },
            .text = AUI_REACT(initial(*contact->displayName)),
        },
    };
}

_<AView> presentation(_<AProperty<AString>> value, bool editing, Modifier modifier = {}) {
    modifier = std::move(modifier) | Expanding { 1, 0 };
    if (editing) {
        return TextField {
            .modifier = std::move(modifier),
            .text = AUI_REACT(*value),
            .onTextChanged = [value](AString text) { *value = std::move(text); },
        };
    }
    return Label { .modifier = std::move(modifier), .text = AUI_REACT(*value) };
}

_<AView> fieldTitle(AString title) {
    return Label {
        .modifier = Modifier {} | FixedSize { 100_dp, {} } | Opacity { 0.5f } | ATextAlign::RIGHT,
        .text = std::move(title),
    };
}

_<AView> fields(const _<Contact>& contact, bool editing) {
    auto row = [editing](AString title, _<AProperty<AString>> value) -> _<AView> {
        if (!editing && (*value)->empty()) {
            return nullptr;
        }
        return Vertical { .modifier = LayoutSpacing { 4_dp } } += {
            Horizontal { .modifier = LayoutSpacing { 4_dp } } += {
                fieldTitle(std::move(title)),
                presentation(std::move(value), editing),
            },
            common_views::divider(),
        };
    };
    return Vertical {
        .modifier = editorStyle(8_dp),
    } += {
        Horizontal { .modifier = Modifier {} | Margin { 8_dp, {} } | LayoutSpacing { 4_dp } } += {
            profilePhoto(contact),
            Centered { .modifier = Expanding {} } += {
                presentation(AUI_PTR_ALIAS(contact, displayName), editing, FontSize { 12_pt }),
            },
        },
        row("Phone", AUI_PTR_ALIAS(contact, phone)),
        row("Address", AUI_PTR_ALIAS(contact, address)),
        row("Email", AUI_PTR_ALIAS(contact, email)),
        row("Homepage", AUI_PTR_ALIAS(contact, homepage)),
        Horizontal { .modifier = Modifier {} | Expanding {} | MinSize { {}, 100_dp } | LayoutSpacing { 4_dp } } += {
            Vertical {} += {
                fieldTitle("Note"),
            },
            _new<ATextArea>() && contact->note,
        },
    };
}

struct EditorState {
    _<Contact> original;
    AProperty<_<Contact>> current;
    std::function<void()> onDelete;

    void toggleEdit() {
        if (current == original) {
            current = _new<Contact>(*original);
            return;
        }
        *original = std::move(**current);
        current = original;
    }

    void drop() {
        if (current == original) {
            onDelete();
            return;
        }
        if (AMessageBox::show(
                dynamic_cast<AWindow*>(ASurface::current()), "Do you really want to discard?",
                "This action is irreversible!", AMessageBox::Icon::NONE, AMessageBox::Button::YES_NO)
            == AMessageBox::ResultButton::YES) {
            current = original;
        }
    }
};

_<AView> actions(const _<EditorState>& state, bool editing) {
    return Horizontal {
        .modifier = editorStyle(4_dp),
    } += {
        SpacerExpanding {},
        Button { .onClick = [state] { state->drop(); } } += {
            Label { .text = editing ? "Discard" : "Delete" },
        },
        Button { .onClick = [state] { state->toggleEdit(); } } += {
            Label { .text = editing ? "Done" : "Edit" },
        },
    };
}
}   // namespace

/// [contactDetails]
_<AView> contactDetailsView(_<Contact> contact, std::function<void()> onDelete) {
    auto state = _new<EditorState>();
    state->original = contact;
    state->current = std::move(contact);
    state->onDelete = std::move(onDelete);

    return Stacked { .modifier = Expanding {} } += AUI_FOR(
        current, ranges::views::single(*state->current) | ranges::views::const_) {
        const bool editing = current != state->original;
        return Vertical { .modifier = Expanding {} } += {
            ScrollArea {} += {
                Centered {} += {
                    fields(current, editing),
                },
            },
            Centered {} += {
                actions(state, editing),
            },
        };
    };
}
/// [contactDetails]
