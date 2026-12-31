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

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <thread>
#include <AUI/Thread/AFuture.h>
#include <AUI/Thread/AAsyncHolder.h>
#include <AUI/Thread/AEventLoop.h>
#include <AUI/Util/kAUI.h>

using namespace std::chrono_literals;

namespace {

/// The deepest cause of an exception chain.
AString rootMessage(const AException& e) {
    std::exception_ptr cause = e.causedBy();
    AString message = e.getMessage();
    while (cause) {
        try {
            std::rethrow_exception(cause);
        } catch (const AException& inner) {
            message = inner.getMessage();
            cause = inner.causedBy();
        } catch (...) {
            break;
        }
    }
    return message;
}

template <typename T>
bool isAbandoned(const AFuture<T>& future) {
    try {
        future.get();
    } catch (const AInvocationTargetException& e) {
        try {
            std::rethrow_exception(e.causedBy());
        } catch (const AFutureAbandonedException&) {
            return true;
        } catch (...) {
        }
    }
    return false;
}

}   // namespace

TEST(Future, CreateSuppliesValue) {
    auto future = AFuture<int>::create([](AFuture<int>::Resolver resolver) { resolver.supplyValue(228); });
    EXPECT_EQ(*future, 228);
}

TEST(Future, CreateSuppliesValueLater) {
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
    EXPECT_FALSE(future.hasResult());
    resolver->supplyValue(1);
    EXPECT_EQ(*future, 1);
}

TEST(Future, SubscribersRunInOrderAndReleaseTheirCaptures) {
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AFuture<int>::create([&](auto r) { resolver = std::move(r); });
    auto owner = std::make_shared<int>(0);
    std::weak_ptr<int> weak = owner;
    future.onValue([owner](int value) { *owner = value; });
    future.onValue([owner](int value) { EXPECT_EQ(*owner, value); });
    future.onCancel([owner] { FAIL() << "unexpected cancellation"; });
    owner.reset();
    EXPECT_FALSE(weak.expired());
    resolver->supplyValue(42);
    EXPECT_TRUE(weak.expired());
}

TEST(Future, OverAlignedSubscriberSurvivesCancellation) {
    struct alignas(64) Subscriber {
        bool& called;
        void operator()() const { called = true; }
    };
    AOptional<AFuture<>::Resolver> resolver;
    auto future = AFuture<>::create([&](auto r) { resolver = std::move(r); });
    bool called = false;
    future.onCancel(Subscriber { called });
    future.cancel();
    EXPECT_TRUE(called);
}

TEST(Future, FirstSubscriberCanDropBothHandlesDuringDelivery) {
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AFuture<int>::create([&](auto r) { resolver = std::move(r); });
    int received = 0;
    future.onValue([&](int) {
        future = nullptr;
        resolver.reset();
    });
    future.onValue([&](int value) { received = value; });
    resolver->supplyValue(42);
    EXPECT_EQ(received, 42);
}

TEST(Future, LostResolverAbandonsTheFuture) {
    auto future = AFuture<int>::create([](AFuture<int>::Resolver) {});
    ASSERT_TRUE(future.hasException());
    EXPECT_TRUE(isAbandoned(future));
}

TEST(Future, ResolverLostLaterAbandonsTheFuture) {
    AOptional<AFuture<>::Resolver> resolver;
    auto future = AFuture<>::create([&](AFuture<>::Resolver r) { resolver = std::move(r); });
    bool failed = false;
    future.onException([&](const AException&) { failed = true; });
    resolver.reset();
    EXPECT_TRUE(failed);
    EXPECT_TRUE(isAbandoned(future));
}

TEST(Future, ExceptionInCreateFailsTheFuture) {
    auto future = AFuture<int>::create([](AFuture<int>::Resolver resolver) {
        auto copy = resolver;   // stays alive until unwinding
        throw AException("boom");
    });
    ASSERT_TRUE(future.hasException());
    EXPECT_FALSE(isAbandoned(future));
    try {
        *future;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "boom");
    }
}

TEST(Future, FirstResultWins) {
    auto future = AFuture<int>::create([](AFuture<int>::Resolver resolver) {
        resolver.supplyValue(1);
        resolver.supplyValue(2);
        resolver.supplyException(std::make_exception_ptr(AException("late")));
    });
    EXPECT_EQ(*future, 1);
}

TEST(Future, FromValueAndFromException) {
    EXPECT_EQ(*AFuture<int>::fromValue(5), 5);
    EXPECT_NO_THROW(*AFuture<>::fromValue());
    auto failed = AFuture<int>::fromException(std::make_exception_ptr(AException("nope")));
    EXPECT_TRUE(failed.hasException());
    EXPECT_THROW(*failed, AInvocationTargetException);
}

TEST(Future, DroppingTheLastFutureCancels) {
    AOptional<AFuture<int>::Resolver> resolver;
    bool cancelled = false;
    {
        auto future = AFuture<int>::create([&](AFuture<int>::Resolver r) {
            r.onCancel([&] { cancelled = true; });
            resolver = std::move(r);
        });
        future.onValue([](int) { ADD_FAILURE() << "a cancelled future has called onValue"; });
    }
    EXPECT_TRUE(cancelled);
    EXPECT_TRUE(resolver->isCancelled());
    resolver->supplyValue(1);   // ignored
}

TEST(Future, SharedReaderKeepsTheOperation) {
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
    auto reader = std::move(future).share();
    auto copy = reader;
    static_assert(std::is_same_v<decltype(copy.get()), const int&>);
    EXPECT_FALSE(resolver->isCancelled());
    resolver->supplyValue(3);
    EXPECT_EQ(copy.get(), 3);
    EXPECT_EQ(&reader.get(), &copy.get());
}

TEST(Future, CancelledFutureDoesNotWaitForever) {
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
    future.cancel();
    EXPECT_TRUE(future.isCancelled());
    EXPECT_THROW(*future, AInvocationTargetException);
}

TEST(Future, KeepAliveRunsTheOperationToTheEnd) {
    AOptional<AFuture<int>::Resolver> resolver;
    int received = 0;
    AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); })
        .onValue([&](int v) { received = v; })
        .keepAlive();
    EXPECT_FALSE(resolver->isCancelled());
    resolver->supplyValue(42);
    EXPECT_EQ(received, 42);
}

TEST(Future, KeptAliveFutureFailsWhenAbandoned) {
    AOptional<AFuture<int>::Resolver> resolver;
    bool failed = false;
    AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); })
        .onException([&](const AException&) { failed = true; })
        .keepAlive();
    resolver.reset();
    EXPECT_TRUE(failed);
}

TEST(Future, ThreadPoolTaskThrows) {
    auto future = AUI_THREADPOOL_X [=]() -> int { throw AException("from the pool"); };
    try {
        *future;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "from the pool");
    }
}

TEST(Future, InterruptedTaskFails) {
    auto future = AUI_THREADPOOL_X [=] {
        AThread::current()->interrupt();
        AThread::interruptionPoint();
    };
    // JUST_WAIT: executed by the waiting thread, the task would interrupt it
    EXPECT_THROW(future.get(AFutureWait::JUST_WAIT), AInvocationTargetException);
}

namespace {

/// Spins without interruption points, so AAbstractThread::interrupt() can't stop it.
void spinFor(std::chrono::milliseconds duration) {
    const auto until = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < until) {
    }
}

struct RunState {
    std::atomic_bool started = false;
    std::atomic_bool released = false;
    std::atomic_bool finished = false;

    void waitUntilStarted() const {
        while (!started) {
            std::this_thread::yield();
        }
    }

    void waitUntilFinished() const {
        while (!finished) {
            std::this_thread::yield();
        }
    }
};

/// Spins without interruption points until the test releases it.
auto blockedTask(const _<RunState>& state) {
    return AUI_THREADPOOL_X [state] {
        state->started = true;
        while (!state->released) {
            std::this_thread::yield();
        }
        state->finished = true;
    };
}

auto spinningTask(const _<RunState>& state) {
    return AUI_THREADPOOL_X [state] {
        state->started = true;
        spinFor(500ms);
        state->finished = true;
    };
}

}   // namespace

TEST(Future, DroppingTheLastFutureDoesNotWaitForARunningTask) {
    auto state = _new<RunState>();
    {
        auto future = blockedTask(state);
        state->waitUntilStarted();
    }
    // the destructor has returned while the task is still running: it can't finish until it is released
    EXPECT_FALSE(state->finished);
    state->released = true;
    state->waitUntilFinished();
}

TEST(Future, WaitAfterCancelWaitsForARunningTask) {
    auto state = _new<RunState>();
    auto future = spinningTask(state);
    state->waitUntilStarted();
    future.cancel();
    future.wait();
    EXPECT_TRUE(state->finished);
}

TEST(Future, AsyncHolderWaitsForARunningTask) {
    auto state = _new<RunState>();
    {
        AAsyncHolder holder;
        holder << spinningTask(state);
        state->waitUntilStarted();
    }
    EXPECT_TRUE(state->finished);
}

TEST(Future, ThenTransformsTheValue) {
    auto chained = AFuture<int>::fromValue(20).then([](int v) { return v + 1; });
    EXPECT_EQ(*chained, 21);
    auto toString = AFuture<int>::fromValue(1).then([](int v) { return AString::number(v); });
    EXPECT_EQ(*toString, "1");
}

TEST(Future, ThenPassesTheExceptionOn) {
    auto chained = AFuture<int>::fromException(std::make_exception_ptr(AException("source")))
                      .then([](int v) { return v; });
    try {
        *chained;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "source");
    }
    auto throwing = AFuture<int>::fromValue(1).then([](int) -> int { throw AException("callback"); });
    EXPECT_THROW(*throwing, AInvocationTargetException);
}

TEST(Future, ThenFlattensAFuture) {
    AOptional<AFuture<AString>::Resolver> second;
    auto chained = AFuture<int>::fromValue(1).then([&](int v) {
        return AFuture<AString>::create([&](AFuture<AString>::Resolver r) { second = std::move(r); });
    });
    static_assert(std::is_same_v<decltype(chained), AFuture<AString>>);
    EXPECT_FALSE(chained.hasResult());
    second->supplyValue("two");
    EXPECT_EQ(*chained, "two");
}

TEST(Future, ThenFlattenedExceptionKeepsTheCause) {
    auto chained = AFuture<int>::fromValue(1).then([](int) {
        return AFuture<int>::fromException(std::make_exception_ptr(AException("second step")));
    });
    try {
        *chained;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "second step");
    }
}

TEST(Future, DroppingChainedFutureCancelsTheFlattenedStep) {
    AOptional<AFuture<int>::Resolver> second;
    {
        auto chained = AFuture<>::fromValue().then([&] {
            return AFuture<int>::create([&](AFuture<int>::Resolver r) { second = std::move(r); });
        });
        EXPECT_FALSE(second->isCancelled());
    }
    EXPECT_TRUE(second->isCancelled());
}

TEST(Future, DroppingChainedFutureCancelsTheSource) {
    AOptional<AFuture<int>::Resolver> resolver;
    {
        auto chained = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); }).then([](int v) {
            return v;
        });
        EXPECT_FALSE(resolver->isCancelled());
    }
    EXPECT_TRUE(resolver->isCancelled());
}

TEST(Future, AllCollectsValuesInOrder) {
    AOptional<AFuture<int>::Resolver> first;
    AOptional<AFuture<AString>::Resolver> second;
    auto all = AFuture<>::all(
        AFuture<int>::create([&](AFuture<int>::Resolver r) { first = std::move(r); }),
        AFuture<AString>::create([&](AFuture<AString>::Resolver r) { second = std::move(r); }),
        AFuture<>::fromValue());
    second->supplyValue("two");
    EXPECT_FALSE(all.hasResult());
    first->supplyValue(1);
    ASSERT_TRUE(all.hasValue());
    auto [a, b, c] = *all;
    EXPECT_EQ(a, 1);
    EXPECT_EQ(b, "two");
    EXPECT_EQ(c, std::monostate {});
}

TEST(Future, AllFailsFastAndCancelsTheRest) {
    AOptional<AFuture<int>::Resolver> slow;
    AOptional<AFuture<int>::Resolver> failing;
    auto all = AFuture<>::all(
        AFuture<int>::create([&](AFuture<int>::Resolver r) { slow = std::move(r); }),
        AFuture<int>::create([&](AFuture<int>::Resolver r) { failing = std::move(r); }));
    failing->supplyException(std::make_exception_ptr(AException("failed")));
    ASSERT_TRUE(all.hasException());
    EXPECT_TRUE(slow->isCancelled());
    try {
        *all;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "failed");
    }
}

TEST(Future, AllOfNothing) {
    auto all = AFuture<>::all();
    EXPECT_TRUE(all.hasValue());
}

TEST(Future, DroppingAllCancelsItsFutures) {
    AOptional<AFuture<int>::Resolver> a;
    AOptional<AFuture<>::Resolver> b;
    {
        auto all = AFuture<>::all(
            AFuture<int>::create([&](AFuture<int>::Resolver r) { a = std::move(r); }),
            AFuture<>::create([&](AFuture<>::Resolver r) { b = std::move(r); }));
    }
    EXPECT_TRUE(a->isCancelled());
    EXPECT_TRUE(b->isCancelled());
}

TEST(Future, AnyTakesTheFirstValue) {
    AOptional<AFuture<int>::Resolver> first;
    AOptional<AFuture<AString>::Resolver> second;
    auto any = AFuture<>::any(
        AFuture<int>::create([&](AFuture<int>::Resolver r) { first = std::move(r); }),
        AFuture<AString>::create([&](AFuture<AString>::Resolver r) { second = std::move(r); }));
    second->supplyValue("second");
    ASSERT_TRUE(any.hasValue());
    EXPECT_EQ(any->index(), 1);
    EXPECT_EQ(std::get<1>(*any), "second");
    EXPECT_TRUE(first->isCancelled());
}

TEST(Future, AnyTakesTheFirstException) {
    AOptional<AFuture<int>::Resolver> first;
    auto any = AFuture<>::any(
        AFuture<int>::create([&](AFuture<int>::Resolver r) { first = std::move(r); }),
        AFuture<int>::fromException(std::make_exception_ptr(AException("first to fail"))));
    ASSERT_TRUE(any.hasException());
    EXPECT_TRUE(first->isCancelled());
}

TEST(Future, AnyOfVoid) {
    auto any = AFuture<>::any(AFuture<>::fromValue(), AFuture<int>::fromValue(1));
    EXPECT_EQ(any->index(), 0);
}

TEST(Future, WithTimeoutPassesTheValue) {
    auto future = AUI_THREADPOOL_X [=] { return 1; };
    EXPECT_EQ(*std::move(future).withTimeout(5s), 1);
}

TEST(Future, WithTimeoutFails) {
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); }).withTimeout(50ms);
    try {
        *future;
        FAIL();
    } catch (const AInvocationTargetException& e) {
        EXPECT_THAT(rootMessage(e), testing::HasSubstr("timed out"));
    }
    EXPECT_TRUE(resolver->isCancelled());
}

TEST(Future, WithTimeoutVoid) {
    auto future = AThread::asyncSleep(10ms).withTimeout(5s);
    EXPECT_NO_THROW(*future);
}

namespace {
AFuture<int> awaitAll(AFuture<int> a, AFuture<int> b) {
    auto [x, y] = co_await AFuture<>::all(std::move(a), std::move(b));
    co_return x + y;
}

AFuture<int> neverResumed(AFuture<int> never) { co_return co_await std::move(never); }
}   // namespace

TEST(Future, CoAwaitAll) {
    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    auto sum = awaitAll(AUI_THREADPOOL_X [=] { return 1; }, AUI_THREADPOOL_X [=] { return 2; }).start();
    while (!sum.hasResult()) {
        loop.iteration();
    }
    EXPECT_EQ(*sum, 3);
}

TEST(Future, CoroutineWaitingForAnAbandonedFutureFails) {
    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    AOptional<AFuture<int>::Resolver> resolver;
    auto source = AFuture<int>::create([&](auto r) { resolver = std::move(r); });
    auto result = neverResumed(std::move(source)).start();
    resolver.reset();
    while (!result.hasResult()) {
        loop.iteration();
    }
    try {
        *result;
        FAIL();
    } catch (const AInvocationTargetException& e) {
        EXPECT_EQ(rootMessage(e), AFutureAbandonedException().getMessage());
    }
}
