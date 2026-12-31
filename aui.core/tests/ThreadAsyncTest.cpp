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

#include <gtest/gtest.h>
#include <AUI/Thread/AFuture.h>
#include <AUI/Thread/AEventLoop.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Util/ARaiiHelper.h>
#include <AUI/Util/AMessageQueue.h>

namespace {

/// A thread that processes its messages until destroyed.
class LoopThread {
public:
    LoopThread() {
        mThread = _new<AThread>([this] {
            AEventLoop loop;
            IEventLoop::Handle h(&loop);
            while (!mStop) {
                loop.iteration();
            }
        });
        mThread->start();
    }

    ~LoopThread() {
        mThread->enqueue([this] { mStop = true; });
        mThread->join();
    }

    [[nodiscard]]
    AAbstractThread* get() const noexcept {
        return mThread.get();
    }

    AAbstractThread* operator->() const noexcept { return get(); }

private:
    std::atomic_bool mStop = false;
    _<AThread> mThread;
};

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

}   // namespace

TEST(ThreadAsync, RunsOnTheThreadAndReturnsTheResult) {
    LoopThread worker;
    auto future = worker->async([] { return AThread::current().get(); });
    EXPECT_EQ(*future, worker.get());
}

TEST(ThreadAsync, NeverRunsInline) {
    auto future = AThread::current()->async([] { return 42; });
    EXPECT_FALSE(future.hasResult());
    AThread::processMessages();
    ASSERT_TRUE(future.hasValue());
    EXPECT_EQ(*future, 42);
}

TEST(ThreadAsync, Void) {
    LoopThread worker;
    std::atomic_int calls = 0;
    auto future = worker->async([&] { ++calls; });
    static_assert(std::is_same_v<decltype(future), AFuture<>>);
    future.wait();
    EXPECT_EQ(calls, 1);
}

TEST(ThreadAsync, ExceptionFailsTheFuture) {
    LoopThread worker;
    auto future = worker->async([]() -> int { throw AException("nope"); });
    try {
        *future;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "nope");
    }
}

TEST(ThreadAsync, MoveOnlyCallable) {
    LoopThread worker;
    auto future = worker->async([value = std::make_unique<int>(7)] { return *value; });
    EXPECT_EQ(*future, 7);
}

TEST(ThreadAsync, CancelledBeforeTheThreadGetsToItIsNotCalled) {
    bool called = false;
    auto future = AThread::current()->async([&] { called = true; });
    future.cancel();
    AThread::processMessages();
    EXPECT_FALSE(called);
}

TEST(ThreadAsync, FutureResultIsFlattened) {
    LoopThread worker;
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = worker->async([&] {
        return AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
    });
    static_assert(std::is_same_v<decltype(future), AFuture<int>>);
    while (!resolver) {
        AThread::sleep(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(future.hasResult());
    resolver->supplyValue(5);
    EXPECT_EQ(*future, 5);
}

TEST(ThreadAsync, FlattenedExceptionKeepsTheCause) {
    auto future = AThread::current()->async([] {
        return AFuture<int>::fromException(std::make_exception_ptr(AException("inner")));
    });
    AThread::processMessages();
    try {
        *future;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), "inner");
    }
}

TEST(ThreadAsync, DroppingTheResultCancelsTheFlattenedFuture) {
    AOptional<AFuture<int>::Resolver> resolver;
    {
        auto future = AThread::current()->async([&] {
            return AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
        });
        AThread::processMessages();
        ASSERT_TRUE(resolver);
        EXPECT_FALSE(resolver->isCancelled());
    }
    EXPECT_TRUE(resolver->isCancelled());
}

TEST(ThreadAsync, CancelledFlattenedFutureFailsTheResult) {
    AOptional<AFuture<int>> inner;
    AOptional<AFuture<int>::Resolver> resolver;
    auto future = AThread::current()->async([&] {
        inner = AFuture<int>::create([&](AFuture<int>::Resolver r) { resolver = std::move(r); });
        return aui::impl::future::Access::pin(*inner);
    });
    AThread::processMessages();
    inner->cancel();
    try {
        *future;
        FAIL();
    } catch (const AException& e) {
        EXPECT_EQ(rootMessage(e), AFutureAbandonedException().getMessage());
    }
}

namespace {
AFuture<std::vector<AAbstractThread*>> hop(AAbstractThread* home, AAbstractThread* worker) {
    std::vector<AAbstractThread*> visited;
    visited.push_back(AThread::current().get());
    co_await worker->switchTo();
    visited.push_back(AThread::current().get());
    co_await home->switchTo();
    visited.push_back(AThread::current().get());
    co_return visited;
}
}   // namespace

TEST(ThreadSwitch, ResumesOnTheThread) {
    AEventLoop loop;
    IEventLoop::Handle h(&loop);
    LoopThread worker;
    auto home = AThread::current().get();
    auto future = hop(home, worker.get()).start();
    while (!future.hasResult()) {
        loop.iteration();
    }
    EXPECT_NO_THROW(*future);
    EXPECT_EQ(*future, (std::vector<AAbstractThread*> { home, worker.get(), home }));
}

static AFuture<int> stayOnThread() {
    co_await AThread::current()->switchTo();
    co_return 1;
}

TEST(ThreadSwitch, SameThreadDoesNotSuspend) {
    auto future = stayOnThread().start();
    ASSERT_TRUE(future.hasValue());
    EXPECT_EQ(*future, 1);
}

static AFuture<bool> awaitOnWorker(AAbstractThread* worker) {
    co_await worker->switchTo();
    co_await (AUI_THREADPOOL_X [=] { AThread::sleep(std::chrono::milliseconds(1)); });
    co_return AThread::current().get() == worker;
}

TEST(ThreadSwitch, FollowingAwaitResumesOnTheSwitchedThread) {
    LoopThread worker;
    auto future = awaitOnWorker(worker.get()).start();
    EXPECT_TRUE(*future);
}

static AFuture<> markReached(AAbstractThread* worker, _<std::atomic_bool> reached) {
    co_await worker->switchTo();
    *reached = true;
}

static AFuture<> switchInChild(AAbstractThread* worker, _<std::atomic_bool> reached) {
    co_await markReached(worker, reached);
}

TEST(ThreadSwitch, DroppingQueuedChildReleasesWholeTree) {
    auto reached = _new<std::atomic_bool>(false);
    auto worker = _new<AThread>([] {});
    auto task = switchInChild(worker.get(), reached).start();
    EXPECT_FALSE(task.hasResult());
    worker = nullptr;
    EXPECT_FALSE(reached->load());
    EXPECT_EQ(reached.use_count(), 1);
    EXPECT_TRUE(task.hasException());
}

TEST(ThreadSwitch, CancelledCoroutineStopsAfterTheSwitch) {
    LoopThread worker;
    auto reached = _new<std::atomic_bool>(false);
    std::atomic_bool release = false;
    // Keep the worker busy until the future is dropped.
    auto busy = worker->async([&] {
        while (!release) {
            std::this_thread::yield();
        }
    });
    {
        auto future = markReached(worker.get(), reached).start();
    }
    release = true;
    auto barrier = worker->async([] {});
    barrier.wait();
    EXPECT_FALSE(reached->load());
    EXPECT_EQ(reached.use_count(), 1);
}

TEST(ThreadAsync, ThreadPoolAsyncReturnsTheResult) {
    auto future = AThreadPool::global().async([] { return 42; });
    EXPECT_EQ(*future, 42);
}

namespace {
struct Context : AObject {
    std::atomic_int calls = 0;
};
}   // namespace

TEST(ThreadAsync, EnqueueWithContextCallsWhileTheContextIsAlive) {
    LoopThread worker;
    auto context = _new<Context>();
    worker->enqueue(context.get(), [context = context.get()] { ++context->calls; });
    worker->async([] {}).wait();   // the messages of the thread are processed in order
    EXPECT_EQ(context->calls, 1);
}

TEST(ThreadAsync, EnqueueWithContextDropsTheCallWhenTheContextIsDestroyed) {
    LoopThread worker;
    bool called = false;
    // keep the thread busy until the context is gone
    worker->enqueue([] { AThread::sleep(std::chrono::milliseconds(100)); });
    {
        auto context = _new<Context>();
        worker->enqueue(context.get(), [&called] { called = true; });
    }
    worker->async([] {}).wait();
    EXPECT_FALSE(called);
}

TEST(ThreadAsync, EnqueueWithContextHoldsTheContextDuringTheCall) {
    LoopThread worker;
    auto context = _new<Context>();
    _weak<Context> weak = context;
    long useCountDuringTheCall = 0;
    worker->enqueue(_weak<Context>(context), [&] { useCountDuringTheCall = weak.lock().use_count(); });
    worker->async([] {}).wait();
    // the test and enqueue hold it, plus the lock() above
    EXPECT_EQ(useCountDuringTheCall, 3);
}

TEST(MessageQueue, RecursiveDispatchOnlySeesNewMessages) {
    for (int count : { 1, 2, 8, 9, 64 }) {
        AMessageQueue<> queue;
        std::vector<int> order;
        queue.enqueue([&] {
            order.push_back(1);
            queue.enqueue([&] { order.push_back(2); });
            queue.processMessages();
            order.push_back(3);
            queue.enqueue([&] { order.push_back(count + 3); });
        });
        for (int i = 1; i < count; ++i) {
            queue.enqueue([&, i] { order.push_back(3 + i); });
        }
        queue.processMessages();
        ASSERT_EQ(order.size(), count + 3);
        for (int i = 0; i < count + 3; ++i) {
            EXPECT_EQ(order[i], i + 1);
        }
        EXPECT_TRUE(queue.empty());
    }
}

TEST(MessageQueue, CaptureDestructorCanEnqueue) {
    AMessageQueue<> queue;
    bool called = false;
    auto onRelease = [&] { queue.enqueue([&] { called = true; }); };
    auto capture = _new<ARaiiHelper<decltype(onRelease)>>(std::move(onRelease));
    queue.enqueue([capture = std::move(capture)] {});
    queue.processMessages();
    EXPECT_TRUE(called);
}

TEST(MessageQueue, ExceptionLeavesNewMessagesPending) {
    AMessageQueue<> queue;
    int calls = 0;
    queue.enqueue([&] {
        queue.enqueue([&] { ++calls; });
        throw AException("stop batch");
    });
    queue.enqueue([] { FAIL() << "the rest of the interrupted batch must be discarded"; });
    EXPECT_THROW(queue.processMessages(), AException);
    ASSERT_EQ(queue.size(), 1);
    queue.processMessages();
    EXPECT_EQ(calls, 1);
}

TEST(MessageQueue, ProducersCanEnqueueDuringDispatch) {
    AMessageQueue<> queue;
    int calls = 0;
    queue.enqueue([&] {
        std::thread producer([&] {
            for (int i = 0; i < 128; ++i) {
                queue.enqueue([&] { ++calls; });
            }
        });
        producer.join();
    });
    queue.processMessages();
    EXPECT_EQ(calls, 128);
}
