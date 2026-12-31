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

#include "AFuture.h"
#include <any>
#include <list>


/**
 * @brief Holds a set of futures keeping them valid.
 * @ingroup core
 * @details
 * <!-- aui:experimental -->
 * Unlike AFutureSet, AAsyncHolder is intended to hold void futures (AFuture<void>), however, non-void types can be also
 * supported (but with extra overhead). When AFuture's task is complete, the AFuture is removed from AAsyncHolder.
 *
 * Guarantees that held futures will never be executed or be during execution after AAsyncHolder is destroyed: the
 * destructor cancels every held future and waits for the tasks that are already running.
 *
 * The guarantee starts when the destructor of AAsyncHolder runs. Class members are destroyed in the reverse order of
 * their declaration, so declare AAsyncHolder after the members its tasks use, usually as the last member. Otherwise,
 * those members are destroyed while the tasks may still be running.
 */
class AAsyncHolder {
public:
    AAsyncHolder() = default;
    ~AAsyncHolder() {
        std::unique_lock lock(mSync);
        mDead = true;   // cancellation calls the removal callbacks; they have nothing to do from now on

        while (!mFutureSet.empty()) {
            auto l = std::move(mFutureSet.last());
            mFutureSet.pop_back();
            lock.unlock();
            l.cancel();
            l.wait();
            l = nullptr;
            lock.lock();
        }

        while (!mCustomTypeFutures.empty()) {
            auto l = std::move(mCustomTypeFutures.back());
            mCustomTypeFutures.pop_back();
            lock.unlock();
            l->cancelAndWait();
            l = nullptr;
            lock.lock();
        }
    }

    template<typename T>
    AAsyncHolder& operator<<(AFuture<T> future) {
        std::unique_lock lock(mSync);
        // Capture the caller thread's event loop at the time of registration. When the future completes on any
        // thread, we notify the event loop so that "while (!async.empty()) { loop.iteration(); }" patterns
        // never deadlock even if the future resolves on a non-event-loop thread.
        _<AAbstractThread> callerThread = AThread::current();
        auto notifyCallerEventLoop = [callerThread] {
            callerThread->notifyCurrentEventLoop();
        };
        // the future is removed when it completes, fails or is cancelled by somebody else
        if constexpr (std::is_same_v<void, T>) {
            auto impl = future.inner();
            mFutureSet << future;
            lock.unlock();
            auto remove = [this, impl, notifyCallerEventLoop] {
                std::unique_lock lock(mSync);
                if (mDead) {
                    return;
                }
                mFutureSet.removeIf([&](const AFuture<>& f) {
                    return f.inner() == impl;
                });
                lock.unlock();
                notifyCallerEventLoop();
            };
            aui::impl::future::Access::subscribe(
                future, remove,
                [this, remove](const AException& e) {
                    if (!mDead) {
                        mOnException(e);
                    }
                    remove();
                },
                remove);
        } else {
            auto uniquePtr = std::make_unique<Future<T>>(future);
            auto it = mCustomTypeFutures.insert(mCustomTypeFutures.end(), std::move(uniquePtr));

            lock.unlock();

            auto remove = [this, it, notifyCallerEventLoop] {
                std::unique_lock lock(mSync);
                if (mDead) {
                    return;
                }
                AUI_ASSERT(!mCustomTypeFutures.empty());
                mCustomTypeFutures.erase(it);
                lock.unlock();
                notifyCallerEventLoop();
            };
            aui::impl::future::Access::subscribe(
                future, [remove](const T&) { remove(); },
                [this, remove](const AException& e) {
                    if (!mDead) {
                        mOnException(e);
                    }
                    remove();
                },
                remove);
        }
        return *this;
    }

    [[nodiscard]]
    std::size_t size() const {
        std::unique_lock lock(mSync);
        return mFutureSet.size() + mCustomTypeFutures.size();
    }

    [[nodiscard]]
    bool empty() const {
        std::unique_lock lock(mSync);
        return mFutureSet.empty() && mCustomTypeFutures.empty();
    }

    void waitForAll() {
        std::unique_lock lock(mSync);
        if (!mFutureSet.empty()) {
            waitAgain:
            auto futureSet = std::move(mFutureSet);
            lock.unlock();
            futureSet.waitForAll();
            lock.lock();
            if (mFutureSet.empty()) {
                mFutureSet = std::move(futureSet);
            } else {
                mFutureSet.insertAll(futureSet);
                goto waitAgain;
            }
        }

        while (!mCustomTypeFutures.empty()) {
            mCustomTypeFutures.front()->wait(lock);
        }
    }

    [[nodiscard]] std::function<void(const AException&)> getOnException() const { return mOnException; }

    void setOnException(std::function<void(const AException&)> callback) {
        std::unique_lock lock(mSync);
        mOnException = std::move(callback);
    }

private:
    struct IFuture {
        virtual ~IFuture() = default;
        virtual void get() = 0;
        virtual void wait(std::unique_lock<AMutex>& lock) = 0;
        virtual void cancelAndWait() = 0;
    };
    bool mDead = false;

    template<typename T>
    struct Future: IFuture {
        void get() override {
            mFuture.cancel();
            *mFuture;
        }
        void wait(std::unique_lock<AMutex>& lock) override {
            auto copy = mFuture;
            lock.unlock();
            copy.wait();
            lock.lock();
        }

        void cancelAndWait() override {
            mFuture.cancel();
            mFuture.wait();
        }

        ~Future() override = default;

        Future(AFuture<T> future) : mFuture(std::move(future)) {}

    private:
        AFuture<T> mFuture;
    };


    mutable AMutex mSync;
    AFutureSet<> mFutureSet;
    std::list<_unique<IFuture>> mCustomTypeFutures;
    std::function<void(const AException&)> mOnException = [](const AException& e) {
        aui::logger().err("AAsyncHolder") << "Unhandled exception in AFuture: " << e;
    };
};
