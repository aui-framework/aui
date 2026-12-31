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

#include <AUI/Util/Assert.h>
#include <memory>
#include <utility>
#include <glib-object.h>

/**
 * @brief Takes care of g_object_ref and g_object_unref() reference counting mechanism of Glib objects.
 * @ingroup core
 * @tparam T
 * @details
 * @exclusivefor{linux}
 */
template<typename T>
class AGlibPtr {
public:
    AGlibPtr() = default;

    ~AGlibPtr() {
        release();
    }

    void release() {
        if (!mValue) {
            return;
        }
        g_object_unref(mValue);
        mValue = nullptr;
    }

    T** operator&() noexcept {
        AUI_ASSERTX(mValue == nullptr, "value already set");
        return &mValue;
    }

    /**
     * @brief Adopts the caller's reference to `value`.
     */
    explicit AGlibPtr(T* value): mValue(value) {}

    /**
     * @brief Takes a new reference to `value`, which the caller keeps owning.
     */
    [[nodiscard]]
    static AGlibPtr retain(T* value) {
        if (value) {
            g_object_ref(value);
        }
        return AGlibPtr(value);
    }

    AGlibPtr(const AGlibPtr<T>& rhs): mValue(rhs.mValue) {
        if (mValue) {
            g_object_ref(mValue);
        }
    }

    AGlibPtr& operator=(const AGlibPtr<T>& rhs) {
        if (this == std::addressof(rhs)) {
            return *this;
        }
        auto value = rhs.mValue;
        if (value) {
            g_object_ref(value);
        }
        release();
        mValue = value;
        return *this;
    }

    AGlibPtr& operator=(T* value) {
        release();
        mValue = value;
        return *this;
    }

    AGlibPtr(AGlibPtr<T>&& rhs) noexcept: mValue(rhs.mValue) {
        rhs.mValue = nullptr;
    }

    AGlibPtr& operator=(AGlibPtr<T>&& rhs) noexcept {
        if (this == std::addressof(rhs)) {
            return *this;
        }
        release();
        mValue = rhs.mValue;
        rhs.mValue = nullptr;
        return *this;
    }

    [[nodiscard]]
    T* value() const noexcept {
        AUI_ASSERT(mValue != nullptr);
        return mValue;
    }

    [[nodiscard]]
    T* operator*() const noexcept {
        return value();
    }

    [[nodiscard]]
    T* operator->() const noexcept {
        return value();
    }


    [[nodiscard]]
    operator T*() const noexcept {
        return value();
    }

    [[nodiscard]]
    explicit operator bool() const noexcept {
        return mValue != nullptr;
    }

private:
    T* mValue = nullptr;
};

/**
 * @brief Weak reference to a Glib object (`GWeakRef`), which does not keep the object alive.
 * @ingroup core
 * @details
 * @exclusivefor{linux}
 */
template<typename T>
class AGlibWeakPtr {
public:
    explicit AGlibWeakPtr(T* value) noexcept {
        g_weak_ref_init(&mRef, value);
    }

    ~AGlibWeakPtr() {
        g_weak_ref_clear(&mRef);
    }

    AGlibWeakPtr(const AGlibWeakPtr&) = delete;
    AGlibWeakPtr& operator=(const AGlibWeakPtr&) = delete;

    /**
     * @return a strong reference to the object, or an empty pointer if it was finalized.
     */
    [[nodiscard]]
    AGlibPtr<T> lock() const noexcept {
        return AGlibPtr<T>(static_cast<T*>(g_weak_ref_get(&mRef)));
    }

private:
    mutable GWeakRef mRef;
};

/**
 * @brief Disconnects a Glib signal handler when destroyed.
 * @ingroup core
 * @details
 * Keeps a reference to the instance, so the instance stays alive until the handler is disconnected.
 * @exclusivefor{linux}
 */
class AGlibSignalConnection {
public:
    AGlibSignalConnection() = default;

    /**
     * @param instance object the handler is connected to.
     * @param handler id returned by `g_signal_connect`.
     */
    AGlibSignalConnection(gpointer instance, gulong handler)
      : mInstance(AGlibPtr<GObject>::retain(G_OBJECT(instance))), mHandler(handler) {}

    AGlibSignalConnection(AGlibSignalConnection&& rhs) noexcept
      : mInstance(std::move(rhs.mInstance)), mHandler(std::exchange(rhs.mHandler, 0)) {}

    AGlibSignalConnection& operator=(AGlibSignalConnection&& rhs) noexcept {
        if (this != std::addressof(rhs)) {
            disconnect();
            mInstance = std::move(rhs.mInstance);
            mHandler = std::exchange(rhs.mHandler, 0);
        }
        return *this;
    }

    ~AGlibSignalConnection() {
        disconnect();
    }

    void disconnect() noexcept {
        if (mHandler != 0) {
            g_signal_handler_disconnect(mInstance.value(), std::exchange(mHandler, 0));
        }
        mInstance.release();
    }

private:
    AGlibPtr<GObject> mInstance;
    gulong mHandler = 0;
};
