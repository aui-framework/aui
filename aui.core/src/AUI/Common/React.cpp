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

#include "React.h"
#include <AUI/Common/AObject.h>
#include <AUI/Common/AAbstractSignal.h>

using namespace aui::react;

namespace {
thread_local DependencyObserverScope* gCurrentScope = nullptr;
}

DependencyObserverScope::DependencyObserverScope(DependencyObserver* observer, Mode mode)
  : mPrevious(std::exchange(gCurrentScope, this)), mObserver(observer), mMode(mode) {
    if (mode == Mode::RESET && observer) {
        observer->disconnectDependencies();
    }
}

DependencyObserverScope::~DependencyObserverScope() {
    gCurrentScope = mPrevious;
    if (mMode == Mode::REUSE && mObserver) {
        mObserver->mObserverConnections.resize(mUsed);
    }
}

void DependencyObserverScope::addDependency(const AAbstractSignal& signal) {
    auto scope = gCurrentScope;
    if (!scope) {
        return;
    }
    if (!scope->mObserver) {
        if (!scope->mCreate) {
            return;
        }
        scope->mObserver = &scope->mCreate();
    }
    auto observer = scope->mObserver;
    auto& subscriptions = observer->mObserverConnections;
    if (scope->mMode == Mode::REUSE) {
        auto& used = scope->mUsed;
        // A signal may be read repeatedly, or in a different order after a branch change.
        for (std::size_t i = 0; i < subscriptions.size(); ++i) {
            if (subscriptions[i].source != &signal) {
                continue;
            }
            // The address can be reused after destruction. The handle also works during emission,
            // when the signal temporarily moves its slot list out of the sender.
            if (!subscriptions[i].connection.value->isConnected()) {
                continue;
            }
            if (i < used) {
                return;
            }
            if (i != used) {
                std::swap(subscriptions[i], subscriptions[used]);
            }
            ++used;
            return;
        }
    } else if (signal.hasOutgoingConnectionsWith(observer)) {
        return;
    }
    auto connection = const_cast<AAbstractSignal&>(signal).addGenericObserver(
        observer, [observer] { observer->invalidate(); });
    subscriptions.push_back({ &signal, std::move(connection) });
    if (scope->mMode == Mode::REUSE) {
        // Keep the active prefix contiguous. Discard obsolete subscriptions on scope exit.
        if (scope->mUsed + 1 != subscriptions.size()) {
            std::swap(subscriptions[scope->mUsed], subscriptions.back());
        }
        ++scope->mUsed;
    }
}
