# Ownership and background tasks

- `_<T>`, `_weak<T>` and `_unique<T>` still work. Their longer names are `AArc<T>`, `AWeakArc<T>` and
  `AUnique<T>`. Replace `aui::ptr::manage` with `manage_shared` and `aui::ptr::fake` with `fake_shared`.
  Only the former owns the object. See [Smart pointers](../../core-smart-pointers.md).
- Replace the old `async { ... }` macro with `AThreadPool::global().async([captures] { ... })`. Keep the
  returned future or store it in an `AAsyncHolder`. Dropping its last owner can cancel the task.
- Replace `ui_thread { ... }` with `AThread::main()->enqueue(receiver, [captures] { ... })` for a receiver
  owned by a shared pointer. The queued work is skipped if the receiver has been destroyed.
  See [Background tasks](../../core-async.md).
