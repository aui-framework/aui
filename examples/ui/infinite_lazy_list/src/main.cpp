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

#include <AUI/Platform/Entry.h>
#include "AUI/Platform/AWindow.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/Thread/AThreadPool.h>
#include "AUI/View/AScrollArea.h"
#include "AUI/View/ASpinnerV2.h"
#include "AUI/View/AForEachUI.h"
#include "AUI/Thread/AAsyncHolder.h"

using namespace aui;
using namespace ass;
using namespace std::chrono_literals;

/// [loadPage]
struct State {
    AProperty<AVector<AString>> items;
    bool loading = false;
    AAsyncHolder asyncTasks;
};

static void loadNextPage(const _<State>& state) {
    if (state->loading) {
        return;
    }
    state->loading = true;
    const auto offset = state->items->size();
    state->asyncTasks << AThreadPool::global().async([weak = state.weak(), offset] {
        AThread::sleep(500ms);   // Simulate a network request.
        auto page = AVector<AString>::generate(20, [offset](size_t i) { return "Item {}"_format(offset + i); });
        AThread::main()->enqueue([weak, page = std::move(page)] {
            if (auto state = weak.lock()) {
                state->items.writeScope()->insertAll(page);
                state->loading = false;
            }
        });
    });
}
/// [loadPage]

/// [lazyList]
static _<AView> myLazyList(_<State> state) {
    auto rows = Vertical {} += AUI_FOR(text, *state->items) {
        return Label { .text = text };
    };
    rows->setKeyFunction(std::hash<AString> {});

    auto spinner = _new<ASpinnerV2>();
    AObject::connect(spinner->redrawn, spinner, [state] { loadNextPage(state); });
    return ScrollArea {} += {
        Vertical {} += {
            rows,
            Centered {} += {
                spinner,
            },
        },
    };
}
/// [lazyList]

AUI_ENTRY {
    auto window = _new<AWindow>("Infinite Lazy List", 200_dp, 300_dp);
    setContent(*window, myLazyList(_new<State>()));
    window->show();

    return 0;
}
