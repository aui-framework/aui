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

#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/Dynamic.h>
#include "AUI/View/ATextField.h"
#include "AUI/View/AScrollArea.h"
#include "AUI/View/AGridSplitter.h"
#include "Spreadsheet.h"

using namespace aui;
using namespace ass;

struct State {
    Spreadsheet spreadsheet { glm::uvec2 { 'Z' - 'A' + 1, 100 } };
};

static _<AView> labelTitle(AString s) {
    return Label { .modifier = Modifier {} | Opacity { 0.5f } | ATextAlign::CENTER, .text = std::move(s) };
}

static _<AView> displayValue(const formula::Value& value) {
    return std::visit(
        aui::lambda_overloaded {
            [](std::nullopt_t) -> _<AView> { return View {}; },
            [](double v) -> _<AView> { return Label { .modifier = ATextAlign::RIGHT, .text = "{}"_format(v) }; },
            [](const AString& text) -> _<AView> { return Label { .text = text }; },
            [](const formula::Range&) -> _<AView> { return Label { .text = "#RANGE?" }; },
        },
        value);
}

static _<AView> cellView(const _<State>& state, glm::uvec2 position) {
    auto display = makeView(Dynamic {
        .modifier = Expanding {},
        .content = AUI_REACT(displayValue(*state->spreadsheet[position].value)),
    });
    auto host = Stacked {
        .modifier = Modifier {} | BackgroundSolidV2 { AColor::WHITE } | MinSize { {}, 20_dp },
    } += {
        display,
    };
    AObject::connect(display->clicked, host, [target = host.get(), state, position] {
        auto& cell = state->spreadsheet[position];
        auto editor = makeView(TextField {
            .modifier = Modifier {} | Expanding {} | MinSize { 0 } | Margin { 0 } | BorderRadius { 0 },
            .text = *cell.expression,
        });
        auto value = target->getViews().first();
        AObject::connect(editor->focusLost, target, [target, &cell, value, input = editor.get()] {
            cell.expression = *input->text();
            target->setViews({ value });
        });
        target->setViews({ editor });
        editor->focus();
    });
    return host;
}

static _<AView> spreadsheet(const _<State>& state) {
    const auto size = state->spreadsheet.size();
    AVector<AVector<_<AView>>> rows(size.y + 1);
    for (auto& row : rows) {
        row.resize(size.x + 1);
    }

    rows[0][0] = View {};
    for (unsigned column = 0; column < size.x; ++column) {
        rows[0][column + 1] = Centered { .modifier = Expanding { 1, 0 } } += {
            labelTitle(Cell::columnName(column)),
        };
    }
    for (unsigned row = 0; row < size.y; ++row) {
        rows[row + 1][0] = labelTitle(Cell::rowName(row));
        for (unsigned column = 0; column < size.x; ++column) {
            rows[row + 1][column + 1] = cellView(state, { column, row });
        }
    }
    return withModifier(
        AGridSplitter::Builder().noDefaultSpacers().withItems(std::move(rows)).build(),
        Modifier {} | Expanding {} | LayoutSpacing { 1_dp } | MinSize { 80_dp * float(size.x), {} });
}

AUI_ENTRY {
    auto window = _new<AWindow>("AUI - 7GUIs - Cells", 500_dp, 400_dp);
    setContent(*window, ScrollArea { .scrollbarAppearance = ScrollbarAppearance { ScrollbarAppearance::ALWAYS } } += {
        spreadsheet(_new<State>()),
    });
    window->show();
    return 0;
}
