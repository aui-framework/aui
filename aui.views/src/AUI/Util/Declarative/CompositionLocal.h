// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Component.h>
#include <AUI/Util/ARaiiHelper.h>
#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace aui {
/**
 * @brief A value available while building a subtree on the calling thread.
 * @details
 * Declare one shared key per purpose, for example `inline const aui::CompositionLocal<int> localDensity { 1 };`.
 * Each call to `provide` shadows that key until the callback returns or throws.
 * Capture `current()` by value for deferred work. See [ui-custom-views] for a reactive example.
 */
template <std::copy_constructible T>
    requires std::is_object_v<T>
class CompositionLocal {
public:
    constexpr explicit CompositionLocal(T defaultValue = {}) : mDefault(std::move(defaultValue)) {}
    CompositionLocal(const CompositionLocal&) = delete;
    CompositionLocal& operator=(const CompositionLocal&) = delete;

    /** Return a copy of the nearest value for this key, or its default. */
    [[nodiscard]] T current() const {
        for (auto scope = mHead(); scope; scope = scope->previous) {
            if (&scope->key == this) {
                return scope->value;
            }
        }
        return mDefault;
    }

    /** Build the content now, including a bare component returned by the callback. */
    template <std::invocable Content>
    decltype(auto) provide(T value, Content&& content) const {
        auto& current = mHead();
        const Scope scope { *this, value, current };
        current = &scope;
        ARaiiHelper restore = [&] { current = scope.previous; };
        if constexpr (Component<std::remove_cvref_t<std::invoke_result_t<Content>>>) {
            return makeView(std::invoke(std::forward<Content>(content)));
        } else {
            return std::invoke(std::forward<Content>(content));
        }
    }

private:
    // The stack lives in provide's call frames. Keys of the same type share only the thread-local head.
    struct Scope {
        const CompositionLocal& key;
        const T& value;
        const Scope* previous;
    };
    // Resolve TLS in the module that created this key even when a DLL and its caller instantiate different copies.
    static const Scope*& head() {
        static thread_local const Scope* current = nullptr;
        return current;
    }
    const Scope*& (*const mHead)() = &head;
    T mDefault;
};
}   // namespace aui
