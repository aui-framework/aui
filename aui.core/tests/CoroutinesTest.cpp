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

#include <array>
#include <coroutine>
#include "AUI/Common/AException.h"
#include "AUI/Thread/AAsyncHolder.h"
#include <AUI/Thread/ACompletableDeferred.h>
#include <thread>
#include "AUI/Thread/AEventLoop.h"
#include "AUI/Thread/AThread.h"

#include <gtest/gtest.h>
#include <AUI/Thread/AFuture.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Util/Util.h>

using namespace std::chrono_literals;

/**
 * @brief Helper function that returns a future completing after 500ms with value 228.
 * @return AFuture<int> that resolves to 228.
 */
static AFuture<int> longTask() {
    return AUI_THREADPOOL_X [=] {
        AThread::sleep(500ms);
        return 228;
    };
}

/**
 * @brief Helper function that returns a future completing after 500ms with an exception.
 * @return AFuture<int> that resolves with AException.
 */
static AFuture<int> longTaskException() {
    return AUI_THREADPOOL_X [=]() -> int {
        AThread::sleep(500ms);
        throw AException("Whoops! Something bad happened");
    };
}

static_assert(!std::is_copy_constructible_v<AFuture<int>>);
static_assert(!std::is_copy_assignable_v<AFuture<int>>);
static_assert(std::is_copy_constructible_v<AFuture<int>::Resolver>);

static AFuture<std::unique_ptr<int>> countStarts(_<int> starts) {
    ++*starts;
    co_return std::make_unique<int>(42);
}

static AFuture<int> awaitChild(_<int> starts) {
    auto child = countStarts(starts);
    EXPECT_EQ(*starts, 0);
    auto value = co_await std::move(child);
    co_return *value;
}

TEST(Coroutines, DirectAwaitStartsChildOnceAndTransfersMoveOnlyResult) {
    auto starts = _new<int>(0);
    auto parent = awaitChild(starts);
    EXPECT_EQ(*starts, 0);
    auto result = std::move(parent).start();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(*result, 42);
    EXPECT_EQ(*starts, 1);
}

static AFuture<int> addToken(AFuture<int> source, _<int> token) {
    auto value = co_await std::move(source);
    co_return value + *token;
}

TEST(Coroutines, DroppingUnstartedCoroutineReleasesOwnedParameters) {
    auto [source, resolver] = aui::impl::future::Access::pending<int>();
    auto token = _new<int>(2);
    {
        auto operation = addToken(std::move(source), token);
        EXPECT_EQ(token.use_count(), 2);
        EXPECT_FALSE(resolver.isCancelled());
    }
    EXPECT_TRUE(resolver.isCancelled());
    EXPECT_EQ(token.use_count(), 1);
}

TEST(Coroutines, CompletedFutureDoesNotKeepParametersAlive) {
    auto [source, resolver] = aui::impl::future::Access::pending<int>();
    auto token = _new<int>(2);
    auto result = addToken(std::move(source), token).start();
    EXPECT_EQ(token.use_count(), 2);
    resolver.supplyValue(40);
    AThread::processMessages();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(token.use_count(), 1);
    EXPECT_EQ(*result, 42);
}

namespace {
struct Argument {
    static AFuture<int> answer() { co_return 41; }

    AFuture<int> nested = nullptr;
    Argument() = default;
    Argument(Argument&&) : nested(answer().start()) {}
};

AFuture<int> addNested(Argument arg, AFuture<int> source) {
    auto value = co_await std::move(source);
    co_return value + *arg.nested;
}
}   // namespace

TEST(Coroutines, NestedCoroutineDuringParameterMoveKeepsIndependentResult) {
    auto [source, resolver] = aui::impl::future::Access::pending<int>();
    auto result = addNested(Argument {}, std::move(source)).start();
    resolver.supplyValue(1);
    AThread::processMessages();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(*result, 42);
}

static AFuture<int> largeFrame(AFuture<int> source) {
    std::array<int, 256> values {};
    values[127] = 42;
    auto index = co_await std::move(source);
    co_return values[index];
}

TEST(Coroutines, LargeFrameCanFinishBeforeItsResultIsConsumed) {
    auto [source, resolver] = aui::impl::future::Access::pending<int>();
    auto result = largeFrame(std::move(source)).start();
    resolver.supplyValue(127);
    AThread::processMessages();
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(*result, 42);
}

static AFuture<int> forwardResult(AFuture<int> source) {
    co_return co_await std::move(source);
}

TEST(Coroutines, LastResultOwnerCanBeReleasedOnAnotherThread) {
    auto [source, resolver] = aui::impl::future::Access::pending<int>();
    auto result = forwardResult(std::move(source)).start();
    resolver.supplyValue(42);
    AThread::processMessages();
    ASSERT_TRUE(result.hasValue());
    std::thread worker([result = std::move(result)]() mutable {
        EXPECT_EQ(*result, 42);
        result = nullptr;
    });
    worker.join();
}

static AFuture<> waitForSource(AFuture<int> pending, _<bool> resumed) {
    try {
        co_await std::move(pending);
    } catch (const AException&) {
        ADD_FAILURE() << "cancelled coroutine received the awaited exception";
    }
    *resumed = true;
}

static AFuture<> waitForChild(AFuture<int> pending, _<bool> resumed) {
    co_await waitForSource(std::move(pending), resumed);
    *resumed = true;
}

TEST(Coroutines, DroppingParentCancelsUnresolvedSource) {
    auto [pending, resolver] = aui::impl::future::Access::pending<int>();
    auto resumed = _new<bool>(false);
    auto parent = waitForChild(std::move(pending), resumed).start();
    parent = nullptr;
    EXPECT_TRUE(resolver.isCancelled());
    AThread::processMessages();
    EXPECT_FALSE(*resumed);
    EXPECT_EQ(resumed.use_count(), 1);
}

TEST(Coroutines, DroppingParentCancelsQueuedChildResumption) {
    auto [pending, resolver] = aui::impl::future::Access::pending<int>();
    auto resumed = _new<bool>(false);
    {
        auto parent = waitForChild(std::move(pending), resumed).start();
        resolver.supplyValue(42);
        EXPECT_FALSE(parent.hasResult());
    }
    AThread::processMessages();
    EXPECT_FALSE(*resumed);
    EXPECT_EQ(resumed.use_count(), 1);
}

static void checkCancelledAwait(auto complete) {
    auto [pending, resolver] = aui::impl::future::Access::pending<int>();
    auto resumed = _new<bool>(false);
    {
        auto goesOutOfScope = waitForSource(std::move(pending), resumed).start();
    }

    AThread::current()->enqueue([] {});
    AThread::processMessages();
    EXPECT_FALSE(*resumed);

    complete(resolver);
    AThread::processMessages();
    EXPECT_FALSE(*resumed);
    EXPECT_EQ(resumed.use_count(), 1) << "cancelled coroutine frame was not released";
}

TEST(Coroutines, CoAwaitCancellation) {
    checkCancelledAwait([](const auto& resolver) { resolver.supplyValue(228); });
}

TEST(Coroutines, CoAwaitCancellationException) {
    checkCancelledAwait([](const auto& resolver) {
        resolver.supplyException(std::make_exception_ptr(AException("failed")));
    });
}

static AFuture<> keepArgument(_<int> testArgumentCapture) {
    co_await AThread::asyncSleep(500ms);
    EXPECT_EQ(*testArgumentCapture, 322) << "argument capture is corrupted";
}

TEST(Coroutines, CoAwaitCorruptionTest) {
    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    AAsyncHolder async;
    async << keepArgument(_new<int>(322));

    auto messWithHeap = [] {
        for (int i = 0; i < 1024; ++i) {
            std::vector<int> zeroes(i);
            AUI_NO_OPTIMIZE_OUT(zeroes);
        }
    };
    messWithHeap();
    while (!async.empty()) {
        loop.iteration();
        messWithHeap();
    }
}

/// [co_await1]
static AFuture<> checkLongTask() {
    auto v228 = co_await longTask();
    EXPECT_EQ(v228, 228);
}

TEST(Coroutines, CoAwait) {
    AAsyncHolder async;
    async << checkLongTask();

    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    while (!async.empty()) {
        loop.iteration();
    }
}
/// [co_await1]

template<typename T>
static T runToCompletion(AFuture<T> operation) {
    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    auto future = std::move(operation).start();
    while (!future.hasResult()) {
        loop.iteration();
    }
    if constexpr (std::is_void_v<T>) {
        future.get();
    } else {
        return std::move(*future);
    }
}

static AFuture<bool> catchException() {
    try {
        co_await longTaskException();
    } catch (const AException&) {
        co_return true;
    }
    co_return false;
}

TEST(Coroutines, CoAwaitException) {
    EXPECT_TRUE(runToCompletion<bool>(catchException()));
}

/// [co_await_thread]
static AFuture<> preserveThread() {
    auto original = AThread::current();
    co_await longTask();
    EXPECT_EQ(AThread::current(), original);
}

TEST(Coroutines, CoAwaitPreservesThread) {
    AAsyncHolder async;
    async << preserveThread();

    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    while (!async.empty()) {
        loop.iteration();
    }
}
/// [co_await_thread]

static auto switch_to_new_thread(std::thread &out) {
    // https://en.cppreference.com/cpp/language/coroutines
    struct awaitable {
        std::thread *p_out;

        bool await_ready() { return false; }

        void await_suspend(std::coroutine_handle<> h) {
            std::thread &out = *p_out;
            if (out.joinable())
                throw std::runtime_error("Output thread parameter not empty");
            out = std::thread([h] { h.resume(); });
        }

        void await_resume() {}
    };
    return awaitable{&out};
}

static AFuture<int> changeThread(_<std::thread> thread) {
    auto original = AThread::current();
    co_await switch_to_new_thread(*thread);
    EXPECT_NE(AThread::current(), original);
    co_return 123;
}

TEST(Coroutines, CoAwait3rdPartyCoro) {
    auto thread = _new<std::thread>();
    auto future = changeThread(thread).start();
    thread->join();
    EXPECT_EQ(*future, 123) << "return value was not delivered correctly";
}

/**
 * @brief A future that is never completed on its own.
 */
static AFuture<int> neverCompletes() {
    // the future holds its own resolver until cancelled, so it's never abandoned either
    return AFuture<int>::create([](AFuture<int>::Resolver resolver) { resolver.onCancel([resolver] {}); });
}

static bool isTimeout(const AException& e) {
    try {
        std::rethrow_exception(e.causedBy());
    } catch (const ATimeoutException&) {
        return true;
    } catch (...) {
        return false;
    }
}

static AFuture<bool> catchesTimeout(AFuture<int> source) {
    try {
        co_await std::move(source);
    } catch (const AException& e) {
        co_return isTimeout(e);
    }
    throw AException("Expected an exception");
}

TEST(Coroutines, TimeoutFires) {
    EXPECT_TRUE(runToCompletion<bool>(catchesTimeout(neverCompletes().withTimeout(100ms))));
}

TEST(Coroutines, TimeoutNotFiredValue) {
    EXPECT_EQ(runToCompletion<int>(forwardResult(longTask().withTimeout(10s))), 228);
}

static AFuture<> sleepWithTimeout() {
    co_await AThread::asyncSleep(50ms).withTimeout(10s);
}

TEST(Coroutines, TimeoutNotFiredVoid) {
    EXPECT_NO_THROW(runToCompletion<void>(sleepWithTimeout()));
}

TEST(Coroutines, TimeoutPropagatesSourceException) {
    EXPECT_FALSE(runToCompletion<bool>(catchesTimeout(longTaskException().withTimeout(10s))));
}

TEST(Coroutines, TimeoutAlreadyCompleted) {
    auto source = AFuture<int>::fromValue(322);
    auto guarded = std::move(source).withTimeout(10s);
    ASSERT_TRUE(guarded.hasValue());
    EXPECT_EQ(*guarded, 322);
}

TEST(Coroutines, TimeoutCancelsSource) {
    auto source = neverCompletes();
    std::atomic_bool cancelled = false;
    source.onCancel([&] { cancelled = true; });

    auto guarded = std::move(source).withTimeout(50ms);
    EXPECT_FALSE(cancelled);

    // the source is released right after the result is supplied, on the timer thread
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!(guarded.hasResult() && cancelled) && std::chrono::steady_clock::now() < deadline) {
        AThread::sleep(5ms);
    }
    ASSERT_TRUE(guarded.hasException());
    EXPECT_TRUE(cancelled) << "the timeout must cancel the source so the producer could abort the operation";
}

TEST(Coroutines, TimeoutResultDestroyedCancelsSource) {
    auto source = neverCompletes();
    bool cancelled = false;
    source.onCancel([&] { cancelled = true; });
    {
        auto guarded = std::move(source).withTimeout(10s);
    }
    EXPECT_TRUE(cancelled);
}

static AFuture<> holdTokenUntilTimeout(_<int> token) {
    try {
        co_await neverCompletes().withTimeout(50ms);
    } catch (const AException&) {
        EXPECT_EQ(*token, 322);
    }
}

TEST(Coroutines, TimeoutCoroutineFrameCleanedUp) {
    auto testArgumentCapture = _new<int>(322);
    runToCompletion<void>(holdTokenUntilTimeout(testArgumentCapture));
    EXPECT_EQ(testArgumentCapture.use_count(), 1) << "coro frame leaked";
}

static AFuture<int> awaitMoveOnlyValue() {
    auto source = AUI_THREADPOOL_X [=] {
        AThread::sleep(50ms);
        return std::make_unique<int>(322);
    };
    auto value = co_await std::move(source).withTimeout(10s);
    co_return *value;
}

TEST(Coroutines, TimeoutMoveOnlyValue) {
    EXPECT_EQ(runToCompletion<int>(awaitMoveOnlyValue()), 322);
}

TEST(Coroutines, OnCancel) {
    {
        auto f = neverCompletes();
        int calls = 0;
        f.onCancel([&] { ++calls; });
        f.cancel();
        f.cancel();
        EXPECT_EQ(calls, 1);
    }
    {   // destruction cancels
        int calls = 0;
        {
            auto f = neverCompletes();
            f.onCancel([&] { ++calls; });
        }
        EXPECT_EQ(calls, 1);
    }
    {   // completed futures are not cancelled
        int calls = 0;
        AOptional<AFuture<int>::Resolver> resolver;
        auto f = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
        f.onCancel([&] { ++calls; });
        resolver->supplyValue(1);
        f.cancel();
        EXPECT_EQ(calls, 0);
    }
    {   // registering on already cancelled future calls immediately
        int calls = 0;
        auto f = neverCompletes();
        f.cancel();
        f.onCancel([&] { ++calls; });
        EXPECT_EQ(calls, 1);
    }
}

static AFuture<int> startOnce(_<std::atomic_int> starts) {
    co_return ++*starts;
}

TEST(Coroutines, FirstObserversStartExactlyOnce) {
    auto starts = _new<std::atomic_int>(0);
    auto future = startOnce(starts);
    std::thread observer([&] { EXPECT_EQ(future.get(), 1); });
    EXPECT_EQ(future.get(), 1);
    observer.join();
    EXPECT_EQ(*starts, 1);
}

TEST(Coroutines, CancelBeforeFirstObservationSkipsBody) {
    auto starts = _new<std::atomic_int>(0);
    auto future = startOnce(starts);
    future.cancel();
    EXPECT_TRUE(future.isCancelled());
    EXPECT_EQ(*starts, 0);
}

static AFuture<> releaseOwner(AFuture<>* owner) {
    *owner = nullptr;
    co_return;
}

TEST(Coroutines, FirstObservationCanReleaseLastOwner) {
    AFuture<> owner = releaseOwner(&owner);
    (void)owner.hasResult();
    EXPECT_TRUE(owner == nullptr);
}

static AFuture<int> awaitSignal(_<ACompletableDeferred<int>> signal) {
    co_return co_await *signal;
}

TEST(Coroutines, DeferredRemembersFirstCompletionBeforeOrAfterAwait) {
    for (bool early : { false, true }) {
        auto signal = _new<ACompletableDeferred<int>>();
        if (early) {
            signal->complete(42);
        }
        auto task = awaitSignal(signal).start(aui::Resume::IMMEDIATE);
        EXPECT_EQ(task.hasResult(), early);
        signal->complete(42);
        signal->complete(43);
        EXPECT_TRUE(signal->isCompleted());
        EXPECT_EQ(task.get(), 42);
        EXPECT_THROW((void)signal->await(), AException);
    }
}
