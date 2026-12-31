// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.     See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library. If not, see <http://www.gnu.org/licenses/>.

#pragma once

#include <AUI/Common/ADeque.h>
#include <AUI/Common/AStaticVector.h>
#include <AUI/Thread/AMutex.h>
#include <AUI/Thread/AFutureCallback.h>
#include <functional>

/**
 * @brief Universal thread-safe message (callback) queue implementation.
 * @ingroup core
 * @details
 * Thread-safe message queue. The implementation supports enqueueing new messages inside the callbacks.
 */
template<typename Mutex = AMutex, typename... Args>
class AMessageQueue {
public:
    using Message = std::function<void(Args...)>;
    using Entry = aui::impl::future::Callback<Args...>;

    /**
     * @brief Add message to the queue to process in processMessages().
     */
    void enqueue(Message message) {
        enqueueOwned(std::move(message));
    }

    // A queued coroutine has a single owner, even when the thread stops before dispatch.
    template<class F>
    void enqueueOwned(F&& fn) {
        Entry entry;
        entry.emplace(std::forward<F>(fn));
        std::unique_lock lock(mSync);
        mMessages << std::move(entry);
    }

    /**
     * @brief Dispatches batches until the queue is empty.
     * @details A recursive call only sees messages enqueued since the current batch was taken.
     * Callbacks and their captures are invoked and destroyed outside the lock.
     */
    void processMessages(Args... args) {
        for (;;) {
            std::unique_lock lock(mSync);
            if (mMessages.empty()) {
                return;
            }

            // Moving a deque can allocate a new empty deque. Keep its storage for small batches.
            // Each invocation owns its batch, including when a callback runs a nested event loop.
            AStaticVector<Entry, 8> batch;
            if (mMessages.size() <= batch.capacity()) {
                for (auto& message : mMessages) {
                    batch.emplace_back(std::move(message));
                }
                mMessages.clear();
                lock.unlock();
                for (auto& message : batch) {
                    message(args...);
                }
            } else {
                auto queue = std::move(mMessages);
                lock.unlock();
                for (auto& message : queue) {
                    message(args...);
                }
            }
        }
    }

    [[nodiscard]]
    std::size_t size() const noexcept {
        std::unique_lock lock(mSync);
        return mMessages.size();
    }

    [[nodiscard]]
    bool empty() const noexcept {
        return size() == 0;
    }

    [[nodiscard]]
    Mutex& sync() noexcept {
        return mSync;
    }

    [[nodiscard]]
    ADeque<Entry>& messages() noexcept {
        return mMessages;
    }

    [[nodiscard]]
    const Mutex& sync() const noexcept {
        return mSync;
    }

    [[nodiscard]]
    const ADeque<Entry>& messages() const noexcept {
        return mMessages;
    }

private:
    ADeque<Entry> mMessages;

    /**
     * @brief Message queue mutex.
     */
    mutable Mutex mSync;
};
