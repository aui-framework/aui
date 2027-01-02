// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Component.h>
#include <AUI/Util/ARaiiHelper.h>
#include "LocalValues.h"
#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace aui {
/**
 * @brief A scoped value for a view tree or a synchronous builder.
 * @details
 * Declare one shared key per purpose, for example `inline const aui::CompositionLocal<int> localDensity { 1 };`.
 * Use `provide(root, value)` and `bind(view)` for existing views, including children supplied through `+=`.
 * The callback overload shadows the key until the callback returns or throws.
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

    /**
     * @brief Read the current tree value during drawing or measurement.
     * @details The active reactive scope tracks changes to the view's ancestry and providers.
     * Outside a provider, the current synchronous scope supplies the fallback. Use `bind(view)`
     * during construction to retain that scope beyond its callback.
     */
    [[nodiscard]] T current(AView& view) const {
        auto& locals = detail::LocalValues::ensure(view);
        react::DependencyObserverScope::addDependency(locals.changed);
        if (auto entry = detail::LocalValues::find(view, this)) {
            return std::any_cast<T>(*entry);
        }
        return current();
    }

    /** Provide a value to an existing subtree, including children attached later. Use a static key. */
    void provide(AView& root, T value) const {
        detail::LocalValues::set(root, { this, std::move(value) });
    }

    /** Follow the nearest provider as the view moves. The construction scope supplies the fallback. */
    [[nodiscard]] _<AProperty<T>> bind(AView& view) const {
        auto read = [key = this, &view, fallback = current()] {
            if (auto entry = detail::LocalValues::find(view, key)) {
                return std::any_cast<T>(*entry);
            }
            return fallback;
        };
        auto value = _new<AProperty<T>>(read());
        auto& locals = detail::LocalValues::ensure(view);
        // The binding owns its subscription. A view can outlive a modifier that used to read this key.
        auto refresh = [key = this, read = std::move(read), weak = _weak<AProperty<T>>(value)](const void* changed) {
            if (changed && changed != key) {
                return;
            }
            if (auto binding = weak.lock()) {
                *binding = read();
            }
        };
        AObject::connect(locals.changed, value, std::move(refresh));
        return value;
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
