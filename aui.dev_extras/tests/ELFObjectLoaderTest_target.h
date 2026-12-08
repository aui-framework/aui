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

#include <coroutine>
#include <exception>
#include <utility>

/**
 * @brief Functions ELFObjectLoaderTest patches: ELFObjectLoaderTest_target.cpp is built into the tests as version 1 and
 * once more as an object file of version 2, the patch (aui.dev_extras/CMakeLists.txt).
 */
namespace elf_loader_target {

/**
 * @brief A coroutine yielding ints.
 */
class Steps {
public:
    struct promise_type {
        int current = 0;

        Steps get_return_object() { return Steps { std::coroutine_handle<promise_type>::from_promise(*this) }; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        std::suspend_always yield_value(int value) noexcept {
            current = value;
            return {};
        }
        void return_void() noexcept {}
        void unhandled_exception() { std::terminate(); }
    };

    explicit Steps(std::coroutine_handle<promise_type> handle) : mHandle(handle) {}
    Steps(Steps&& o) noexcept : mHandle(std::exchange(o.mHandle, {})) {}
    Steps(const Steps&) = delete;
    ~Steps() {
        if (mHandle) {
            mHandle.destroy();
        }
    }

    /**
     * @return the next value; -1 when the coroutine is over.
     */
    int next() {
        mHandle.resume();
        return mHandle.done() ? -1 : mHandle.promise().current;
    }

private:
    std::coroutine_handle<promise_type> mHandle;
};

/**
 * @brief The version of the code: 1, 2 after the patch.
 */
int version();

/**
 * @brief The version times 100 from a `static` function, which has a namesake in ELFObjectLoaderTest.cpp.
 */
int namesake100();

/**
 * @brief A global variable: the patch uses the one of the executable, so it keeps its state. +1 a call, +10 after the
 * patch.
 */
int countCall();

/**
 * @brief A thread_local of the executable: +1 a call, +100 after the patch.
 */
int bumpCounter();

/**
 * @brief answer() of ELFObjectLoaderTest.cpp through a pointer (position independent code takes its address from the
 * GOT) plus the version.
 */
int answerPlusVersion();

/**
 * @brief Yields 10, 11; after the patch 20, 21, 22: another frame layout and more suspend points.
 */
Steps steps();

/**
 * @brief Loops until stopSpinning(). The patch hooks it while a thread is in the loop, on the page it makes writable.
 */
void spin();

/**
 * @brief Whether a thread is in the loop of spin(), past the bytes the patch overwrites with a jump.
 */
bool spinning();

void stopSpinning();

/**
 * @brief Defined in ELFObjectLoaderTest.cpp, another translation unit: 40.
 */
int answer();

}   // namespace elf_loader_target
