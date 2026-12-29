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

#include <range/v3/all.hpp>
#include <AUI/View/AForEachUI.h>
#include <AUI/Platform/Entry.h>
#include "AUI/Platform/AWindow.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include "AUI/View/AScrollArea.h"
#include <AUI/View/ATextField.h>
#include <AUI/View/AText.h>
#include "model/PredefinedContacts.h"

#include <view/ContactDetailsView.h>
#include <view/common.h>
#include <AUI/View/ASpacerFixed.h>
#include "AUI/Platform/AMessageBox.h"
#include <AUI/Layout/AStackedLayout.h>

using namespace aui;
using namespace ass;

static constexpr auto CONTACTS_SORT = ranges::actions::sort(std::less {}, [](const _<Contact>& c) -> decltype(auto) {
    return *c->displayName;
});

static AChar groupLetter(const AString& s) { return s.empty() ? AChar(U'_') : s.utf8().first(); }

static AVector<_<Contact>> initialContacts() {
    return predefined::PERSONS
           | ranges::views::transform([](const Contact& contact) { return _new<Contact>(contact); })
           | ranges::to_vector
           | CONTACTS_SORT;
}

struct ContactsState {
    AProperty<AVector<_<Contact>>> contacts = initialContacts();
    APropertyPrecomputed<std::size_t> contactCount = [this] { return contacts->size(); };
    AProperty<_<Contact>> selectedContact = nullptr;
    AProperty<AString> searchQuery;
    APropertyPrecomputed<AString> searchQueryLowercased = [this] { return searchQuery->lowercase(); };

    void deleteCurrentContact() {
        if (selectedContact == nullptr) {
            return;
        }
        if (AMessageBox::show(
                dynamic_cast<AWindow*>(AWindow::current()), "Do you really want to delete?",
                "This action is irreversible!", AMessageBox::Icon::NONE, AMessageBox::Button::YES_NO)
            != AMessageBox::ResultButton::YES) {
            return;
        }
        contacts.writeScope()->removeFirst(selectedContact);
        selectedContact = nullptr;
    }
};

static _<AView> contactPreview(_<ContactsState> state, const _<Contact>& contact) {
    auto preview = Vertical {} += {
        Label {
            .modifier = Modifier {} | Padding { 8_dp, 0 } | Margin { 0 } | ATextOverflow::ELLIPSIS,
            .text = AUI_REACT(contact->displayName),
        },
        common_views::divider(),
    };
    AObject::connect(preview->clicked, preview, [state, contact] { state->selectedContact = contact; });
    return preview;
}

/// [contactsList]
static _<AView> contactsList(_<ContactsState> state) {
    auto matches = ranges::views::filter([state](const _<Contact>& contact) {
        const auto& query = *state->searchQueryLowercased;
        return query.empty() || contact->displayName->lowercase().contains(query)
               || contact->note->lowercase().contains(query);
    });
    auto byInitial = ranges::views::chunk_by([state](const _<Contact>& lhs, const _<Contact>& rhs) {
        return !state->searchQuery->empty() || groupLetter(lhs->displayName) == groupLetter(rhs->displayName);
    });

    return Vertical {} += AUI_FOR(group, *state->contacts | matches | byInitial) {
        auto rows = Vertical {} += AUI_FOR(contact, group) {
            return contactPreview(state, contact);
        };
        if (!state->searchQuery->empty()) {
            return rows;
        }
        const auto& first = *ranges::begin(group);
        return Vertical {} += {
            Label {
                .modifier = Modifier {} | Opacity { 0.5f } | Padding { 12_dp, 0, 4_dp }
                            | Margin { 0 } | FontSize { 8_pt },
                .text = groupLetter(first->displayName),
            },
            common_views::divider(),
            rows,
        };
    };
}
/// [contactsList]

static _<AView> contactDetails(_<ContactsState> state, const _<Contact>& contact) {
    auto details = contactDetailsView(contact, [state] { state->deleteCurrentContact(); });
    AObject::connect(contact->displayName.changed, details, [state] {
        *state->contacts.writeScope() |= CONTACTS_SORT;
    });
    return details;
}

AUI_ENTRY {
    auto window = _new<AWindow>("AUI Contacts", 600_dp, 300_dp);
    auto state = _new<ContactsState>();
    const auto countStyle = Modifier {} | FontSize { 10_pt } | ATextAlign::CENTER | Margin { 8_dp };
    auto contacts = Vertical { .modifier = Padding { 0, 8_dp } } += {
        SpacerFixed { .space = 8_dp },
        TextField {
            .text = AUI_REACT(state->searchQuery),
            .onTextChanged = [state](AString text) { state->searchQuery = std::move(text); },
        },
        SpacerFixed { .space = 8_dp },
        withModifier(AText::fromString(predefined::DISCLAIMER), ATextAlign::CENTER),
        SpacerFixed { .space = 8_dp },
        contactsList(state),
        Label {
            .modifier = AUI_REACT(countStyle | (state->searchQuery->empty() ? Visibility::VISIBLE : Visibility::GONE)),
            .text = AUI_REACT("{} contact(s)"_format(state->contactCount)),
        },
    };
    const auto panelStyle = Modifier {} | Expanding {} | MinSize { 300_dp } | BackgroundSolidV2 { AColor::WHITE };
    auto details = Stacked { .modifier = panelStyle } += AUI_FOR(
        contact, ranges::yield_if(state->selectedContact != nullptr, *state->selectedContact)) {
        return contactDetails(state, contact);
    };
    setContent(
        *window,
        Horizontal {} += {
            ScrollArea { .modifier = Modifier {} | Expanding { 0, 1 } | MinSize { 200_dp } } += {
                contacts,
            },
            details,
        });
    window->setModifier(Padding { 0 });
    window->show();
    return 0;
}
