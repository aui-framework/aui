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

#include <ctre.hpp>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include "AUI/View/ADropdownList.h"
#include "AUI/Model/AListModel.h"
#include "AUI/View/ATextField.h"
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include "AUI/Platform/AMessageBox.h"

using namespace aui;
using namespace ass;
using namespace std::chrono;

constexpr auto REGEX_DATE = ctre::match<"([0-9]+)\\.([0-9]+)\\.([0-9]{4})">;

struct DateTextFieldState {
    AProperty<AOptional<system_clock::time_point>> parsed;
};

auto formatDate(system_clock::time_point date) { return "{0:%d}.{0:%m}.{0:%G}"_format(date); }

AOptional<system_clock::time_point> parseDate(AStringView s) {
    auto std = s.bytes();
    auto match = REGEX_DATE.match(std);
    if (!match) {
        return std::nullopt;
    }
    year_month_day ymd(
        year(std::stoi(match.get<3>().str())), month(std::stoi(match.get<2>().str())),
        day(std::stoi(match.get<1>().str())));
    if (!ymd.ok()) {
        return std::nullopt;
    }
    return sys_days(ymd);
}

/// [date_field]
auto dateTextField(_<DateTextFieldState> state) {
    return makeView(TextField {
        .modifier = AUI_REACT(Modifier {} | BackgroundSolidV2 {
            state->parsed->hasValue() ? AColor::WHITE : AColor::RED,
        }),
        .text = state->parsed->hasValue() ? formatDate(state->parsed->value()) : AString {},
        .onTextChanged = [state](AString text) { state->parsed = parseDate(text); },
    });
}
/// [date_field]

struct State {
    DateTextFieldState departureDate { .parsed = system_clock::now() }, returnDate { .parsed = system_clock::now() };
    AProperty<bool> isReturnFlight = false;
    bool isValid() const {
        if (!departureDate.parsed->hasValue()) {
            return false;
        }
        if (!isReturnFlight) {
            return true;
        }
        if (!returnDate.parsed->hasValue()) {
            return false;
        }
        if (departureDate.parsed->value() > returnDate.parsed->value()) {
            return false;
        }
        return true;
    };
};

AUI_ENTRY {
    // Create state instance
    _<State> state = _new<State>();

    // Create window
    auto window = _new<AWindow>("AUI - 7GUIs - Book Flight", 150_dp, 50_dp);

    // Set contents
    window->setContents(
        Centered {} += {
          Vertical { .modifier = LayoutSpacing { 4_dp } } += {
            _new<ADropdownList>(AListModel<AString>::make({ "one-way flight", "return flight" })) AUI_LET {
                    AObject::connect(AUI_REACT(state->isReturnFlight ? 1 : 0), it, [&it = *it](int newSelection) {
                        it.selectionId() = newSelection;
                    });
                    AObject::connect(it->selectionId().changed, AObject::GENERIC_OBSERVER, [=](int newSelection) {
                        state->isReturnFlight = newSelection == 1;
                    });
                },
            dateTextField(AUI_PTR_ALIAS(state, departureDate)),
            dateTextField(AUI_PTR_ALIAS(state, returnDate))
                AUI_LET { AObject::connect(state->isReturnFlight, AUI_SLOT(it)::setEnabled); },
            (Button {
               .onClick =
                   [=] {
                       AString msg = "Departure - {}"_format(formatDate(state->departureDate.parsed->value()));
                       if (state->isReturnFlight) {
                           msg += "\nReturn - {}"_format(formatDate(state->returnDate.parsed->value()));
                       }
                       AMessageBox::show(window.get(), "You've booked the flight", msg);
                   } } += {
               Label { .text = "Book" },
             }) AUI_LET { AObject::connect(AUI_REACT(state->isValid()), AUI_SLOT(it)::setEnabled); },
          },
        });

    window->show();
    return 0;
}
