# Ownership and background tasks

- `_<T>`, `_weak<T>` and `_unique<T>` still work. Their longer names are `AArc<T>`, `AWeakArc<T>` and
  `AUnique<T>`. Replace `aui::ptr::manage` with `manage_shared` and `aui::ptr::fake` with `fake_shared`.
  Only the former owns the object. See [Smart pointers](../../core-smart-pointers.md).
- Replace the old `async { ... }` macro with `AThreadPool::global().async([captures] { ... })`. Keep the
  returned future or store it in an `AAsyncHolder`. Dropping its last owner can cancel the task.
- Replace `ui_thread { ... }` with `AThread::main()->enqueue(receiver, [captures] { ... })` for a receiver
  owned by a shared pointer. The queued work is skipped if the receiver has been destroyed.
  See [Background tasks](../../core-async.md).

## Futures and coroutines

These changes also apply when upgrading from **AUI 8.0.0-rc.31**. In AUI 7 and rc.31, copying a future gave
another handle to the same operation. A coroutine returning `AFuture<T>` started executing as soon as it was called.

```cpp
// AUI 7 and 8.0.0-rc.31
AFuture<int> load(int id) {
    co_return co_await fetchValue(id);
}

auto result = load(42);
auto other = result;
```

In AUI 8, the same signature now starts on demand. To preserve immediate execution for callers, keep
the public return type and call `start()` inside an ordinary function.

```cpp
// AUI 8
AFuture<int> loadImpl(int id) {
    co_return co_await fetchValue(id);
}

AFuture<int> load(int id) {
    return loadImpl(id).start();
}

auto result = load(42).share();
auto other = result;
```

**Check when the body must run.** Both `auto task = loadImpl(42);` and `AFuture<int> task = loadImpl(42);`
still compile. Neither runs the body until the first wait, result query, callback registration, sharing or
submission to an `AAsyncHolder`. That first use determines the starting thread. Use `.start()` when side
effects must happen immediately. Passing coroutine calls to `AFuture<>::all` starts all inputs.
Dropping the last handle before first use skips the body entirely.

Pass owning values to a free or static coroutine. Move a member coroutine's state into parameters and keep any
captures in an ordinary wrapper. Ordinary lazy coroutines reject references and implicit object parameters. A raw pointer,
a string view or a span still compiles and can dangle before the first line executes.

C++20 coroutine support is required for all builds. Remove any build option that previously disabled
coroutines and reconfigure consumers that conditionally compiled their coroutine code.

### Decide who owns each result

| Existing use | AUI 8 |
|---|---|
| One consumer taking `future` by value | Pass `std::move(future)` and remove later uses. |
| `[future] { ... }` | Use `[future = std::move(future)]` for a move-only callback or capture a shared reader. |
| `co_await future` | `co_await std::move(future)` for a named handle. Await temporaries directly. |
| `holder << future` | Register observers first, then use `holder << std::move(future)`. |
| `future.then(fn)` or `future.withTimeout(d)` | Use `std::move(future).then(fn)` or `std::move(future).withTimeout(d)`. |
| Multiple readers | Call `std::move(future).share()` once and copy the reader. |

Shared readers provide `hasResult()` and blocking `get()`. For a non-void result, keep a reader alive while using
the returned const reference. To observe completion without blocking, register `onValue` handlers before handing
the future to its owner. See [Background tasks](../../core-async.md).

During migration, turn discarded results into build errors on Clang and GCC.

```cmake
target_compile_options(my_app PRIVATE -Werror=unused-value -Werror=unused-result)
```

Review repeated `std::move` calls manually. A moved-from variable stays in scope, so a second move can compile.

### Code that drains a message queue

Prefer `queue.processMessages()`. Custom event loops accessing `queue.messages()` directly must move each
entry out before removing it. An entry can own a suspended coroutine and is move-only. Invoke it after
releasing the queue lock. Destroying an undelivered continuation releases the suspended call chain.

```cpp
// AUI 8, inside the queue lock
auto message = std::move(messages.front());
messages.pop_front();
lock.unlock();
message();
```
