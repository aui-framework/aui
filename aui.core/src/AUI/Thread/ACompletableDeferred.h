// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Thread/AFuture.h>

/**
 * @brief A one-shot result for a single waiter. Completion can precede the wait.
 */
template <class T = void>
class ACompletableDeferred {
public:
    [[nodiscard]] bool isCompleted() const noexcept { return mState.second.hasResult(); }

    void complete() requires std::is_void_v<T> {
        auto resolver = mState.second;
        resolver.supplyValue();
    }

    template <class U>
        requires std::constructible_from<T, U&&>
    void complete(U&& value) {
        auto resolver = mState.second;
        resolver.supplyValue(T(std::forward<U>(value)));
    }

    [[nodiscard]] AFuture<T> await() & {
        if (mState.first == nullptr) {
            throw AException("ACompletableDeferred already awaited");
        }
        return std::move(mState.first);
    }

private:
    std::pair<AFuture<T>, typename AFuture<T>::Resolver> mState = aui::impl::future::Access::pending<T>();
};
