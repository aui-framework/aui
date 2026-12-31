// SPDX-License-Identifier: MPL-2.0
#pragma once

template <class T>
class ACompletableDeferred;

namespace aui::impl::future {
template <class T>
struct ResultSlot {
    std::optional<T> value;
    template <class V>
    void return_value(V&& v) { value.emplace(std::forward<V>(v)); }
};
template <>
struct ResultSlot<void> {
    void return_void() {}
};
template <class T>
struct CoPromiseType : ResultSlot<T> {
    using Resolver = typename AFuture<T>::Resolver;
    std::variant<std::coroutine_handle<>, Resolver> continuation;
    std::exception_ptr error;
    RunContext* context = nullptr;

    template <class U>
    auto await_transform(AFuture<U>&& source) {
        auto awaiter = std::move(source).operator co_await();
        awaiter.context = context;
        return awaiter;
    }

    template <class U>
    auto await_transform(ACompletableDeferred<U>& signal) {
        return await_transform(signal.await());
    }

    template <class A>
        requires requires(A& a) { a.await_ready(); a.await_resume(); }
    auto await_transform(A&& source) {
        struct Checked {
            A awaiter;
            RunContext* context = nullptr;
            bool await_ready() { return awaiter.await_ready(); }
            decltype(auto) await_suspend(std::coroutine_handle<CoPromiseType> handle) {
                return awaiter.await_suspend(handle);
            }
            decltype(auto) await_resume() {
                if (context)
                    context->checkCancellation();
                return awaiter.await_resume();
            }
        };
        return Checked { std::forward<A>(source), context };
    }

    std::coroutine_handle<> rootHandle() noexcept {
        return context ? context->root : std::coroutine_handle<CoPromiseType>::from_promise(*this);
    }

    auto get_return_object() noexcept {
        return AFuture<T>(*this);
    }
    auto initial_suspend() noexcept { return std::suspend_always {}; }
    auto final_suspend() noexcept {
        struct Final {
            CoPromiseType& p;
            bool await_ready() noexcept {
                if (auto* r = std::get_if<Resolver>(&p.continuation)) {
                    if (p.error)
                        r->supplyException(p.error);
                    else if constexpr (std::is_void_v<T>)
                        r->supplyValue();
                    else
                        r->supplyValue(std::move(*p.value));
                    return true;
                }
                return false;
            }
            auto await_suspend(std::coroutine_handle<>) noexcept {
                return std::get<0>(p.continuation);
            }
            void await_resume() noexcept {}
        };
        return Final { *this };
    }
    void unhandled_exception() noexcept { error = std::current_exception(); }
};

}   // namespace aui::impl::future

template <class T, class... Args>
struct std::coroutine_traits<AFuture<T>, Args...> {
    static_assert((!std::is_reference_v<Args> && ...),
                  "Pass owned arguments to AFuture coroutines by value. Avoid borrowing this or a lambda.");
    using promise_type = aui::impl::future::CoPromiseType<T>;
};

template <class T>
auto AFuture<T>::materialize(std::uintptr_t storage, aui::Resume resume, bool cancel) const -> Observation {
    using namespace aui::impl::future;
    auto run = std::make_unique<typename Inner::Running>();
    auto* result = static_cast<Inner*>(run.get());
    // Concurrent first observers can race. Only the winner may touch the suspended frame.
    if (!mStorage.compare_exchange_strong(storage, reinterpret_cast<std::uintptr_t>(result),
                                         std::memory_order_acq_rel)) {
        return { reinterpret_cast<Inner*>(storage) };
    }
    auto h = frame(storage);
    auto& promise = h.promise();
    run->root = h;
    run->immediate = resume == aui::Resume::IMMEDIATE;
    promise.context = run.release();
    promise.continuation.template emplace<1>(Resolver(result, Adopt {}));
    if (cancel || result->isCancelled()) {
        result->cancel();
        h.destroy();
    } else {
        h.resume();
    }
    return { result, true };
}

template <class T>
auto AFuture<T>::operator co_await() && {
    if (*this == nullptr)
        throw AException("Empty or already consumed AFuture");
    struct Awaiter {
        AFuture<T> f;
        aui::impl::future::RunContext* context = nullptr;
        Frame child() const noexcept {
            auto storage = f.mStorage.load(std::memory_order_relaxed);
            return storage & FRAME ? frame(storage) : Frame {};
        }

        bool await_ready() const noexcept { return !child() && (f.hasResult() || f.isCancelled()); }
        std::coroutine_handle<> await_suspend(std::coroutine_handle<> outer) {
            if (auto h = child()) {
                h.promise().context = context;
                h.promise().continuation = outer;
                return h;
            }
            using namespace aui::impl::future;
            if (context) {
                std::unique_lock lock(context->lock);
                context->checkCancellation();
                context->stop.emplace([child = Access::pin(f)] { child.cancel(); });
            }
            Access::onComplete(f, [outer, thread = AThread::current(), run = context](const auto&) {
                if (run) {
                    std::unique_lock lock(run->lock);
                    auto stop = std::move(run->stop);
                    lock.unlock();
                }
                if (run && run->immediate && thread == AThread::current()) {
                    outer.resume();
                } else {
                    thread->enqueueResume(outer, run ? run->root : outer);
                }
            });
            return std::noop_coroutine();
        }
        T await_resume() {
            if (context)
                context->checkCancellation();
            if (auto h = child()) {
                auto& promise = h.promise();
                if (promise.error)
                    std::rethrow_exception(promise.error);
                if constexpr (!std::is_void_v<T>)
                    return std::move(*promise.value);
                else
                    return;
            }
            if constexpr (!std::is_void_v<T>)
                return std::move(*f);
            else
                *f;
        }
    };
    return Awaiter { std::move(*this) };
}
