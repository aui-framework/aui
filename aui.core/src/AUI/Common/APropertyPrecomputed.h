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

#include <memory>
#include "AObjectBase.h"
#include "ASignal.h"
#include "AUI/Util/AEvaluationLoopException.h"
#include <AUI/Common/detail/property.h>
#include <AUI/Common/React.h>

namespace aui::react {

/**
 * @brief Reactive expression produced by AUI_REACT macro.
 */
template <aui::invocable F>
struct Expression {
    F expression;
};

template <aui::invocable F>
Expression<F> makeExpression(F&& f) {
    return Expression<F>{ std::forward<F>(f) };
}

}   // namespace aui::react

/**
 * @brief Readonly property that holds a value computed by an expression.
 * @ingroup property-system
 * @ingroup reactive
 * @details
 * <!-- aui:experimental -->
 * A computed property caches the result of a [reactive](aui::react) expression.
 * Assign a new lambda or `AUI_REACT` expression to change the calculation while keeping subscribers.
 * The computed value itself is read-only.
 *
 * It's convenient to access values from another properties inside the expression. The properties accessed during
 * invocation of the expression are tracked behind the scenes so they become dependencies of `APropertyPrecomputed`
 * automatically. If one of the tracked properties fires `changed` signal, `APropertyPrecomputed` invalidates its
 * `T`. `APropertyPrecomputed` follows [lazy semantics](aui::lazy) so the expression is re-evaluated and the new
 * result is applied to `APropertyPrecomputed` as soon as the latter is accessed for the next time.
 *
 * In other words, it allows to specify relationships between different object properties and reactively update
 * `APropertyPrecomputed` value whenever its dependencies change. `APropertyPrecomputed<T>` is somewhat similar to
 * [Qt Bindable Properties](https://doc.qt.io/qt-6/bindableproperties.html).
 *
 * ```cpp
 * APropertyPrecomputed<int> total = [&] { return *price; };
 * total = [&] { return *price * *quantity; };
 * ```
 *
 * ## Global state example
 *
 * `APropertyPrecomputed` can cache a value that depends on the outside world (filesystem, registry, etc.) and does not
 * track any AUI property. Declare it as a global variable, define it in a cpp file and call `invalidate()` whenever
 * the underlying state is changed:
 *
 * ```cpp
 * // platform/Autostart.h
 * namespace platform {
 * extern APropertyPrecomputed<bool> isAutostartEnabled;
 * void setAutostartEnabled(bool enabled);
 * }
 * ```
 * ```cpp
 * // platform/win32/Autostart.cpp, platform/linux/Autostart.cpp
 * APropertyPrecomputed<bool> platform::isAutostartEnabled = [] {
 *     return startupEntryExists(); // queried lazily, then cached
 * };
 *
 * void platform::setAutostartEnabled(bool enabled) {
 *     AUI_DEFER { isAutostartEnabled.invalidate(); }; // next access re-evaluates the expression
 *     if (enabled) { createStartupEntry(); } else { removeStartupEntry(); }
 * }
 * ```
 * ```cpp
 * CheckBox {
 *   .checked = AUI_REACT(*platform::isAutostartEnabled),
 *   .onCheckedChange = [](bool v) { platform::setAutostartEnabled(v); },
 * }
 * ```
 *
 * <!-- aui:parse_tests aui.core/tests/PropertyPrecomputed.cpp -->
 */
template <typename T>
struct APropertyPrecomputed final : aui::react::DependencyObserver,
                                    std::enable_shared_from_this<APropertyPrecomputed<T>> {
    using Underlying = T;
    using Factory = std::function<T()>;

    template <aui::factory<T> F>
    APropertyPrecomputed(F&& expression) : mCurrentValue(track(std::forward<F>(expression))) {}

    template <typename F>
    APropertyPrecomputed(aui::react::Expression<F>&& expression): APropertyPrecomputed(std::forward<F>(expression.expression)) {}

    ~APropertyPrecomputed() override {
        // A capture can change a dependency while mCurrentValue is being destroyed.
        disconnectDependencies();
    }

    APropertyPrecomputed(const APropertyPrecomputed&) = delete;
    APropertyPrecomputed(APropertyPrecomputed&&) noexcept = delete;

    /** Replace the expression outside evaluation and change delivery. An unobserved property stays lazy. */
    template <aui::factory<T> F>
    APropertyPrecomputed& operator=(F&& expression) {
        if (changed.isAtSignalEmissionState()) {
            throw AEvaluationLoopException();
        }
        const auto keepAlive = this->weak_from_this().lock();
        auto previous = mCurrentValue.exchangeInitializer(track(std::forward<F>(expression)));
        disconnectDependencies();
        invalidate();
        return *this;
    }

    template <typename F>
    APropertyPrecomputed& operator=(aui::react::Expression<F>&& expression) {
        return *this = std::move(expression.expression);
    }

    template <ASignalInvokable SignalInvokable>
    void operator^(SignalInvokable&& t) {
        t.invokeSignal(nullptr);
    }

    /**
     * @brief Marks this precomputed property to be reevaluated.
     * @details
     * In common, you won't need to use this function. APropertyPrecomputed is reevaluated automatically as soon as one
     * updates a property expression depends on.
     */
    void invalidate() override {
        // Destroying the cached value or delivering changed can release the last external owner.
        const auto keepAlive = this->weak_from_this().lock();
        mCurrentValue.reset();
        if (this->changed) {
            if (this->changed.isAtSignalEmissionState()) {
                mCurrentValue.setEvaluationLoopTrap();
                return;
            }
            emit this->changed(value());
        }
    }

    const AObjectBase* boundObject() const { return this; }

    [[nodiscard]]
    const T& value() const {
        aui::react::DependencyObserverScope::addDependency(changed);
        return mCurrentValue;
    }

    [[nodiscard]] operator const T&() const { return value(); }

    [[nodiscard]]
    const T& operator*() const {
        return value();
    }

    [[nodiscard]]
    const T* operator->() const noexcept {
        return &value();
    }

signals:
    emits<T> changed;

private:
    template <class F>
    auto track(F&& expression) {
        return [this, expression = std::forward<F>(expression)] {
            using Scope = aui::react::DependencyObserverScope;
            Scope scope(this, Scope::Mode::REUSE);
            return expression();
        };
    }

    aui::lazy<T> mCurrentValue;
};

template <aui::invocable<> Factory>
APropertyPrecomputed(Factory&& f) -> APropertyPrecomputed<std::decay_t<std::invoke_result_t<Factory>>>;

static_assert(APropertyReadable<APropertyPrecomputed<int>>, "APropertyPrecomputed must be a APropertyReadable");


template <typename Expr>
struct aui::detail::ConnectionSourceTraits<aui::react::Expression<Expr>> {
    /**
     * @brief Helper function for AObject::connect to make connection.
     */
    template <aui::convertible_to<AObjectBase*> Object, aui::not_overloaded_lambda Lambda>
    decltype(auto) connect(aui::react::Expression<Expr> source, Object objectBase, Lambda&& lambda) {
        aui::tuple_visitor<typename aui::lambda_info<Lambda>::args>::for_each_all([&]<typename ExtractedType>() {
            using T = std::decay_t<ExtractedType>;
            auto precomputed = _new<APropertyPrecomputed<T>>(std::move(source.expression));
            auto& precomputedValue = *precomputed;   // extract reference to precomputed, because we'll std::move the
                                                     // shared_ptr
            return AObject::connect(
                precomputedValue, objectBase,
                [keepMeAlive = std::move(precomputed), lambda = std::forward<Lambda>(lambda)](const T& value) {
                    std::invoke(lambda, value);
                });
        });
    }
};

/**
 * @brief Explicitly denotes a [reactive](reactive.md) expression.
 * @ingroup useful_macros
 * @ingroup reactive
 * @details
 * AUI_REACT is a core component of AUI Framework's [reactive](reactive.md) reactive programming model. It's used to
 * create [reactive](reactive.md) expressions that automatically update UI elements when their dependent values
 * change.
 *
 * The expression is a C++ expression that depends on AProperty values:
 *
 * ```cpp
 * AUI_REACT(expression)
 * ```
 *
 * ## Basic example
 *
 * This creates a label that automatically updates when property `mCounter` changes:
 *
 * <!-- aui:snippet examples/7guis/counter/src/main.cpp counter -->
 *
 * ## Formatted label example
 *
 * <!-- aui:snippet examples/7guis/timer/src/main.cpp example -->
 *
 * ### Implementation details
 *
 * When used in declarative UI building, `AUI_REACT` creates an instance of `APropertyPrecomputed<T>` behind the scenes,
 * which:
 *
 * 1. Evaluates the expression initially.
 * 2. Sets up observers for all dependent properties.
 * 3. Re-evaluates when dependencies change.
 *
 * The macros itself consists of a lambda syntax with forced `[=]` capture and explicit `decltype(auto)` return type.
 * The lambda is wrapped with aui::react::Expression to be strongly typed.
 *
 * The `decltype(auto)` return type is used to avoid property copy when referenced.
 *
 * ## Implicit `this` capture
 *
 * `[=]` copies *local variables* by value, but inside a member function it implicitly captures `this` (a pointer)
 * and accesses data members through it. When `AUI_REACT` is used inside a member `operator()` of a temporary
 * custom-view struct, that `this` dangles as soon as the enclosing full-expression ends, silently breaking
 * reactivity (the precomputed property outlives the struct and re-evaluates against freed members).
 *
 * On Clang and GCC 16 or newer, `AUI_REACT` promotes the C++20 "implicit `this` capture via `[=]`"
 * deprecation into an error locally. Free functions and lambdas that reference only local variables keep working;
 * referencing a data member (i.e. capturing `this`) fails to build. Copy the members into locals first:
 *
 * ```cpp
 * _<AView> operator()() {
 *     auto value = this->value, min = this->min, max = this->max; // copy contract::In (shared_ptr) into locals
 *     return Slider { .value = AUI_REACT((*value - *min) / (*max - *min)), ... };
 * }
 * ```
 */
// clang-format off
#if AUI_COMPILER_CLANG
#    define AUI_DETAIL_REACT_CAPTURE(...)                              \
        _Pragma("clang diagnostic push")                              \
        _Pragma("clang diagnostic error \"-Wdeprecated-this-capture\"") \
        [=]() -> decltype(auto) { return (__VA_ARGS__); }             \
        _Pragma("clang diagnostic pop")
#elif AUI_COMPILER_GCC && __GNUC__ >= 16
// GCC rejects diagnostic pragmas in argument lists. Put them in a block and return only the value-capturing lambda.
#    define AUI_DETAIL_REACT_CAPTURE(...)                             \
        [&] {                                                        \
            _Pragma("GCC diagnostic push")                           \
            _Pragma("GCC diagnostic error \"-Wdeprecated\"")           \
            return [=]() -> decltype(auto) { return (__VA_ARGS__); }; \
            _Pragma("GCC diagnostic pop")                            \
        }()
#else
#    define AUI_DETAIL_REACT_CAPTURE(...) [=]() -> decltype(auto) { return (__VA_ARGS__); }
#endif
// clang-format on

#define AUI_REACT(...) ::aui::react::makeExpression(AUI_DETAIL_REACT_CAPTURE(__VA_ARGS__))
