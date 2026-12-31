// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cassert>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace aui::impl::future {

// A subscription has a single owner. Keep a coroutine handle and its shared thread pointer inline,
// including on standard libraries where std::function allocates for non-trivial captures.
template <typename... Args>
class Callback {
private:
    struct Operations {
        void (*invoke)(void*, Args...);
        void (*move)(void*, void*) noexcept;
        void (*destroy)(void*) noexcept;
    };

    template <typename F>
    static constexpr Operations OPERATIONS = {
        [](void* p, Args... args) { std::invoke(*static_cast<F*>(p), args...); },
        [](void* dst, void* src) noexcept {
            auto* f = static_cast<F*>(src);
            std::construct_at(static_cast<F*>(dst), std::move(*f));
            std::destroy_at(f);
        },
        [](void* p) noexcept { std::destroy_at(static_cast<F*>(p)); },
    };

    alignas(void*) std::byte mStorage[4 * sizeof(void*)];
    const Operations* mOperations = nullptr;

public:
    Callback() noexcept = default;
    Callback(const Callback&) = delete;
    Callback& operator=(const Callback&) = delete;

    Callback(Callback&& other) noexcept : mOperations(std::exchange(other.mOperations, nullptr)) {
        if (mOperations) {
            mOperations->move(mStorage, other.mStorage);
        }
    }

    ~Callback() {
        if (mOperations) {
            mOperations->destroy(mStorage);
        }
    }

    template <typename F>
    void emplace(F&& f) {
        assert(!mOperations);
        using T = std::decay_t<F>;
        if constexpr (sizeof(T) <= sizeof(mStorage) && alignof(T) <= alignof(void*) &&
                      std::is_nothrow_move_constructible_v<T>) {
            std::construct_at(reinterpret_cast<T*>(mStorage), std::forward<F>(f));
            mOperations = &OPERATIONS<T>;
        } else {
            emplace([ptr = std::make_unique<T>(std::forward<F>(f))](Args... args) { std::invoke(*ptr, args...); });
        }
    }

    explicit operator bool() const noexcept { return mOperations != nullptr; }
    void operator()(Args... args) { mOperations->invoke(mStorage, args...); }
};
}   // namespace aui::impl::future
