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

#include <AUI/Common/AObjectBase.h>
#include <functional>

/**
 * @defgroup reactive Reactive expressions
 * @details
 * Reactive expressions are a way to create dynamic values that automatically update when their dependencies change.
 * They're particularly useful for creating computed properties that depend on other properties.
 *
 * ```cpp
 * APropertyPrecomputed<int> sum = [&] {
 *   return property1 + property2;  // automatically tracks dependencies
 * };
 * ```
 *
 * This creates a readonly property that computes its value based on other properties. Dependencies are automatically
 * tracked when the expression accesses other properties. The value is recomputed lazily when accessed after
 * dependencies change.
 */

/**
 * @brief Reactive expressions namespace.
 */
namespace aui::react {
struct DependencyObserver : AObjectBase {
    friend struct API_AUI_CORE DependencyObserverScope;

public:
    virtual void invalidate() = 0;

protected:
    void disconnectDependencies() { mObserverConnections.clear(); }

private:
    struct Subscription {
        const AAbstractSignal* source;
        AAbstractSignal::AutoDestroyedConnection connection;
    };
    AVector<Subscription> mObserverConnections;
};

struct API_AUI_CORE DependencyObserverScope {
    /** Choose how successive evaluations share subscriptions. */
    enum class Mode {
        RESET,
        REUSE,
        /** Collect dependencies across multiple constraint probes until the next RESET. */
        ACCUMULATE,
    };
    explicit DependencyObserverScope(DependencyObserver* observer, Mode mode = Mode::RESET);
    /** Reuse an existing observer or create one on the first property read. */
    DependencyObserverScope(DependencyObserver* observer, std::function<DependencyObserver&()> create)
      : DependencyObserverScope(observer, Mode::REUSE) {
        mCreate = std::move(create);
    }
    DependencyObserverScope(const DependencyObserverScope&) = delete;
    DependencyObserverScope& operator=(const DependencyObserverScope&) = delete;
    ~DependencyObserverScope();

    /**
     * @brief Adds observer to the specified signal, if called inside a reactive expression evaluation.
     */
    static void addDependency(const AAbstractSignal& signal);

private:
    DependencyObserverScope* mPrevious;
    DependencyObserver* mObserver;
    std::size_t mUsed = 0;
    Mode mMode;
    std::function<DependencyObserver&()> mCreate;
};
}   // namespace aui::react
