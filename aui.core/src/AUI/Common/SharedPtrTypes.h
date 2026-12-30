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

#include <memory>
#include <functional>
#include <optional>
#include <type_traits>
#include <AUI/Util/Assert.h>
#include <AUI/Traits/concepts.h>

class AObject;

#ifdef AUI_SHARED_PTR_FIND_INSTANCES
#include <AUI/api.h>
#include <AUI/Util/APimpl.h>
#include <map>
#include <set>
#include <mutex>
#include <AUI/Reflect/AClass.h>

class API_AUI_CORE AStacktrace;

namespace aui::impl::shared_ptr {
    struct InstancesDict {
        std::recursive_mutex sync;
        std::map<void*, std::set<void*>> map;
    };

    API_AUI_CORE InstancesDict& instances() noexcept;
    API_AUI_CORE void printAllInstancesOf(void* ptrToSharedPtr) noexcept;
}

#endif

namespace aui {

template<typename T>
class Arc;

template<typename T>
class WeakArc;

template<typename T, typename Deleter = std::default_delete<T>>
using Unique = std::unique_ptr<T, Deleter>;

/**
 * @brief An std::weak_ptr with AUI extensions.
 * @tparam T
 */
template<typename T>
class WeakArc : public std::weak_ptr<T> {
private:
    using super = std::weak_ptr<T>;

public:
    using super::weak_ptr;

    WeakArc(const WeakArc<T>& v) noexcept: std::weak_ptr<T>(v) {}
    WeakArc(WeakArc<T>&& v) noexcept: std::weak_ptr<T>(std::move(v)) {}
    WeakArc(const std::weak_ptr<T>& v): std::weak_ptr<T>(v) {}
    WeakArc(std::weak_ptr<T>&& v) noexcept: std::weak_ptr<T>(std::move(v)) {}

    Arc<T> lock() const noexcept {
        return static_cast<Arc<T>>(super::lock());
    }

    WeakArc& operator=(const std::weak_ptr<T>& v) noexcept {
        super::weak_ptr::operator=(v);
        return *this;
    }

    WeakArc& operator=(std::weak_ptr<T>&& v) noexcept {
        super::weak_ptr::operator=(std::move(v));
        return *this;
    }

    WeakArc& operator=(const WeakArc<T>& v) noexcept {
        super::weak_ptr::operator=(v);
        return *this;
    }

    WeakArc& operator=(WeakArc<T>&& v) noexcept {
        super::weak_ptr::operator=(std::move(v));
        return *this;
    }

    WeakArc& operator=(const std::shared_ptr<T>& v) noexcept {
        super::weak_ptr::operator=(v);
        return *this;
    }

    WeakArc& operator=(std::shared_ptr<T>&& v) noexcept {
        super::weak_ptr::operator=(std::move(v));
        return *this;
    }

    WeakArc& operator=(const Arc<T>& v) noexcept {
        super::weak_ptr::operator=(v);
        return *this;
    }

    WeakArc& operator=(Arc<T>&& v) noexcept {
        super::weak_ptr::operator=(std::move(v));
        return *this;
    }
};

/**
 * @brief Allows to specialize an implicit conversion for `shared_ptr<T>` from `F`.
 */
template <typename F>
struct implicit_shared_ptr_ctor;

struct ptr;

/**
 * @brief An std::shared_ptr with AUI extensions.
 * @details
 * !!! note
 *
 *     Of course, it is not good tone to define a class with _ type but it significantly increases coding speed. Instead
 *     of writing every time std::shared_ptr you should write only the _ symbol.
 *
 * Arc stands for atomic reference counter
 */
template<typename T>
class Arc : public std::shared_ptr<T> {
    friend struct aui::ptr;
private:
    using super = std::shared_ptr<T>;

    Arc(T* raw, std::nullopt_t): std::shared_ptr<T>(raw) {

    }

#ifdef AUI_SHARED_PTR_FIND_INSTANCES
    friend API_AUI_CORE void aui::impl::shared_ptr::printAllInstancesOf(void* ptrToSharedPtr) noexcept;
    struct InstanceDescriber;

    static AStacktrace makeStacktrace();

    struct InstanceDescriber {
        aui::fast_pimpl<AStacktrace, sizeof(std::vector<int>) + 8, alignof(std::vector<int>)> stacktrace;
        Arc<T>* self;
        T* pointingTo;

        InstanceDescriber(Arc<T>* self): stacktrace(Arc<T>::makeStacktrace()), self(self), pointingTo(self->get()) {
            if (pointingTo == nullptr) return;
            std::unique_lock lock(aui::impl::shared_ptr::instances().sync);
            aui::impl::shared_ptr::instances().map[pointingTo].insert(self);
            //std::printf("[AUI_SHARED_PTR_FIND_INSTANCES] %s << %p\n", AClass<T>::name().toStdString().c_str(), pointingTo);
        }

        InstanceDescriber(const InstanceDescriber&) = delete;
        InstanceDescriber(InstanceDescriber&&) = delete;

        ~InstanceDescriber() {
            if (pointingTo == nullptr) return;
            auto& inst = aui::impl::shared_ptr::instances();
            std::unique_lock lock(inst.sync);
            if (auto mapIt = inst.map.find(pointingTo); mapIt != inst.map.end()) {
                auto setIt = mapIt->second.find(self);
                AUI_ASSERT(setIt != mapIt->second.end());
                mapIt->second.erase(setIt);
                if (mapIt->second.empty()) {
                    //inst.map.erase(it);
                }
            }
            //std::printf("[AUI_SHARED_PTR_FIND_INSTANCES] %s >> %p\n", AClass<T>::name().toStdString().c_str(), pointingTo);
        }
    } mInstanceDescriber = this;

#endif

public:
    using stored_t = T;


#ifdef AUI_SHARED_PTR_FIND_INSTANCES
    void printAllInstances() {
        aui::impl::shared_ptr::printAllInstancesOf(this);
    }
    void printAllInstances() const {
        const_cast<Arc<T>&>(*this).printAllInstances();
    }
#endif

    using std::shared_ptr<T>::shared_ptr;

    /**
     * @brief Constructs a shared_ptr which shares ownership of the object managed by `v`.
     * @details
     * Constructs a shared_ptr which shares ownership of the object managed by `v`. If `v` manages no object, `*this`
     * manages no object either.
     */
    Arc(const std::shared_ptr<T>& v): std::shared_ptr<T>(v) {}

    /**
     * @brief Move-constructs a shared_ptr from `v`.
     * @details
     * After the construction, `*this` contains a copy of the previous state of `v`, `v` is empty and its stored pointer
     * is null.
     *
     * In comparison to copy-constructing, the move-constructor is cheaper, as it does not require an atomic operation.
     */
    Arc(std::shared_ptr<T>&& v) noexcept: std::shared_ptr<T>(std::move(v)) {}

    /**
     * @brief Constructs a shared_ptr which shares ownership of the object managed by `v`.
     * @details
     * Constructs a shared_ptr which shares ownership of the object managed by `v`. If `v` manages no object, `*this`
     * manages no object either.
     */
    Arc(const Arc& v): std::shared_ptr<T>(v) {}

    /**
     * @brief Move-constructs a shared_ptr from `v`.
     * @details
     * After the construction, `*this` contains a copy of the previous state of `v`, `v` is empty and its stored pointer
     * is null.
     *
     * In comparison to copy-constructing, the move-constructor is cheaper, as it does not require an atomic operation.
     */
    Arc(Arc&& v) noexcept: std::shared_ptr<T>(std::move(v)) {}

    /**
     * @brief Constructs a shared_ptr which shares ownership of the object managed by `v`.
     * @details
     * Throws `std::bad_weak_ptr` if expired.
     */
    Arc(const std::weak_ptr<T>& v): std::shared_ptr<T>(v) {}

    /**
     * @brief Constructs a shared_ptr which shares ownership of the object managed by `v`.
     * @details
     * Throws `std::bad_weak_ptr` if expired.
     */
    Arc(const WeakArc<T>& v): std::shared_ptr<T>(v) {}

    template <typename F>
    Arc(F&& f)
        requires requires(F&& f) {
            { aui::implicit_shared_ptr_ctor<std::decay_t<F>>{}(std::forward<F>(f)) } -> aui::convertible_to<std::shared_ptr<T>>;
        }
      : std::shared_ptr<T>(aui::implicit_shared_ptr_ctor<std::decay_t<F>>{}(std::forward<F>(f))) {}

    Arc& operator=(const Arc& rhs) noexcept {
        std::shared_ptr<T>::operator=(rhs);
        return *this;
    }

    Arc& operator=(Arc&& rhs) noexcept {
        std::shared_ptr<T>::operator=(std::forward<Arc>(rhs));
        return *this;
    }

    /**
     * <p>Trap constructor</p>
     * <p>In order to make shared pointer from the raw one, please explicitly specify how do you want manage memory by
     * using either <code>aui::ptr::manage</code> or <code>aui::ptr::fake</code>.
     */
    Arc(T* v) = delete;

    /**
     * @return weak reference
     */
    [[nodiscard]]
    WeakArc<T> weak() const {
        return WeakArc<T>(*this);
    }

    template<typename SignalField, typename Object, typename Function>
    inline Arc<T>& connect(SignalField signalField, Object object, Function&& function);

    template<typename SignalField, typename Function>
    inline Arc<T>& connect(SignalField signalField, Function&& function);


    template <typename Functor>
    const Arc<T>& operator^(Functor&& functor) const {
        functor(*this);
        return *this;
    }

    /**
     * @brief Dereferences the stored pointer.
     * @details
     * On a debug build, throws an assertion failure if the stored pointer is `nullptr`, otherwise behaviour is
     * undefined.
     */
    [[nodiscard]]
    std::add_lvalue_reference_t<T> value() const {
#if AUI_DEBUG
        AUI_ASSERTX(super::get() != nullptr, "an attempt to dereference a null pointer");
#endif
        return *super::get();
    }

    /**
     * @brief Dereferences the stored pointer.
     * @details
     * On a debug build, throws an assertion failure if the stored pointer is `nullptr`, otherwise behaviour is
     * undefined.
     */
    [[nodiscard]]
    std::add_lvalue_reference_t<T> operator*() const {
        return value();
    }

    /**
     * @brief Dereferences the stored pointer.
     * @details
     * On a debug build, throws an assertion failure if the stored pointer is `nullptr`, otherwise behaviour is
     * undefined.
     */
    [[nodiscard]]
    std::add_pointer_t<T> operator->() const {
        return &value();
    }

    // forward ranged-for loops
    auto begin() const requires requires(T& t) { t.begin(); } {
        return super::operator->()->begin();
    }
    auto end() const requires requires(T& t) { t.end(); } {
        return super::operator->()->end();
    }
    auto begin() requires requires(T& t) { t.begin(); } {
        return super::operator->()->begin();
    }
    auto end() requires requires(T& t) { t.end(); } {
        return super::operator->()->end();
    }

    // operators

    template<typename Arg>
    requires requires (T&& l, Arg&& r) { std::forward<T>(l) << std::forward<Arg>(r); }
    const Arc<T>& operator<<(Arg&& value) const {
        (*super::get()) << std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    Arc<T>& operator<<(Arg&& value) {
        (*super::get()) << std::forward<Arg>(value);
        return *this;
    }

    template<typename... Arg>
    auto operator()(Arg&&... value) const requires std::is_invocable_v<T, Arg...> {
        return (*super::get())(std::forward<Arg>(value)...);
    }

    template<typename Arg>
    requires requires (T&& l, Arg&& r) { std::forward<T>(l) + std::forward<Arg>(r); }
    const Arc<T>& operator+(Arg&& value) const {
        (*super::get()) + std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    requires requires (T&& l, Arg&& r) { std::forward<T>(l) & std::forward<Arg>(r); }
    const Arc<T>& operator&(Arg&& value) const {
        (*super::get()) & std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    requires requires (T&& l, Arg&& r) { std::forward<T>(l) | std::forward<Arg>(r); }
    const Arc<T>& operator|(Arg&& value) const {
        (*super::get()) | std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    Arc<T>& operator+(Arg&& value) {
        (*super::get()) + std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    const Arc<T>& operator*(Arg&& value) {
        (*super::get()) * std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    requires requires (T&& l, Arg&& r) { std::forward<T>(l) - std::forward<Arg>(r); }
    const Arc<T>& operator-(Arg&& value) const {
        (*super::get()) - std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    Arc<T>& operator-(Arg&& value) {
        (*super::get()) - std::forward<Arg>(value);
        return *this;
    }

    template<typename Arg>
    requires requires (T&& l, Arg&& r) { std::forward<T>(l) >> std::forward<Arg>(r); }
    const Arc<T>& operator>>(Arg&& value) const {
        (*super::get()) >> std::forward<Arg>(value);
        return *this;
    }

    template<typename...Args>
    Arc<T>& operator()(const Args&... value) {
        (*super::get())(value...);
        return *this;
    }

    template<typename...Args>
    auto operator()(Args&&... value) {
        return (*super::get())(std::forward<Args>(value)...);
    }
};

}

template<typename T>
using AArc = aui::Arc<T>;

template<typename T>
using AWeakArc = aui::WeakArc<T>;

template<typename T, typename Deleter = std::default_delete<T>>
using AUnique = aui::Unique<T, Deleter>;

/**
 * Deprecated, use AArc or aui::Arc instead
 */
template<typename T>
using _ = AArc<T>;

/**
 * Deprecated, use AWeakArc or aui::WeakArc instead
 */
template<typename T>
using _weak = AWeakArc<T>;

/**
 * Deprecated, use AUnique or aui::Unique instead
 */
template<typename T, typename Deleter = std::default_delete<T>>
using _unique = AUnique<T, Deleter>;

namespace aui {

struct ptr {
    /**
     * @brief Creates unique_ptr from raw pointer and a deleter.
     * @tparam T The type of the object to manage.
     * @tparam Deleter The type of the custom deleter function or functor.
     * @param ptr A raw pointer to the object that the unique pointer will manage.
     * @param deleter A custom deleter that will be used to destroy the managed object.
     * @return A unique pointer that takes ownership of the raw pointer using the specified deleter.
     * @details
     * Creates a unique pointer with a custom deleter.
     *
     * `unique_ptr` could not deduce T and Deleter by itself. Use this function to avoid this restriction.
     * By using this function, the lifetime of the pointer is delegated to std::unique_ptr. Specified Deleter will
     * free the wrapped pointer. The default deleter is std::default_delete. You may want to specialize
     * `std::default_delete<T>` struct to specify a default deleter for T, in this case you can omit the deleter
     * argument of this function.
     */
    template<typename T, typename Deleter = std::default_delete<T>>
    static _unique<T, Deleter> manage_unique(T* ptr, Deleter deleter = Deleter{}) {
        return { ptr, std::move(deleter) };
    }

    /**
     * @brief Delegates memory management of the raw pointer <code>T* raw</code> to the shared pointer, which is
     * returned.
     * @tparam T any type
     * @param raw raw pointer to manage memory of
     * @return shared pointer
     */
    template<typename T>
    static AArc<T> manage_shared(T* raw);

    /**
     * @brief Delegates memory management of the raw pointer <code>T* raw</code> to the shared pointer, which is
     * returned, with a deleter functor.
     * @tparam T any type
     * @tparam Deleter object implementing <code>operator()(T*)</code>
     * @param raw raw pointer to manage memory of
     * @param deleter
     * @return shared pointer
     */
    template<typename T, typename Deleter>
    static AArc<T> manage_shared(T* raw, Deleter deleter);

    /**
     * @brief Creates fake shared pointer to <code>T* raw</code> with empty destructor, which does nothing. It's useful
     * when some function accepts a shared pointer but you have only a raw one.
     * @tparam T any type.
     * @param raw raw pointer to manage memory of.
     * @return shared pointer.
     */
    template<typename T>
    static AArc<T> fake_shared(T* raw);

    /**
     * @brief Downcasts `std::enable_shared_from_this<base class>` to the derived class `T`.
     * @tparam T class which derived from a class that implements `std::enable_shared_from_this`.
     * @param raw pointer to the `T` class.
     * @return Shared pointer.
     * @details
     * `std::enable_shared_from_this` provides a shared pointer to itself, however, if inheritance takes place, type
     * is lost, requiring manual downcasting.
     *
     * Downcasts `std::enable_shared_from_this<base class>` to the derived class `T` by the aliasing constructor of
     * the shared pointer. This eliminates the need of expensive downcasting, maintaining memory safety.
     */
    template <typename T>
    static AArc<T> shared_from_this(T* raw) {
        return AArc<T>(raw->shared_from_this(), raw);
    }

    /**
     * @brief Downcasts `std::enable_shared_from_this<base class>` to the derived class `T`.
     * @tparam T class which derived from a class that implements `std::enable_shared_from_this`.
     * @param raw pointer to the `T` class.
     * @return Weak pointer.
     * @details
     * `std::enable_shared_from_this` provides a shared pointer to itself, however, if inheritance takes place, type
     * is lost, requiring manual downcasting.
     *
     * Downcasts `std::enable_shared_from_this<base class>` to the derived class `T` by the aliasing constructor of
     * the shared pointer. This eliminates the need of expensive downcasting, maintaining memory safety.
     */
    template <typename T>
    static AWeakArc<T> weak_from_this(T* raw) {
        // std::weak_ptr not having an aliasing constructor is clearly intentional rather than oversight --
        // although i dont understand reasons behind it.
        // Use weak_from_this() (C++17, non-throwing) instead of shared_from_this() to avoid bad_weak_ptr when the
        // object is not owned by a shared_ptr (e.g. AApplication which is a static local variable).
        auto sharedBase = raw->weak_from_this().lock();
        if (!sharedBase) {
            return {};
        }
        return AWeakArc<T>(AArc<T>(std::move(sharedBase), raw));
    }

    /**
     * @brief Constructs an alias to shared_ptr.
     * @param owner the shared_ptr to share ownership information with.
     * @param to unmanaged reference
     * @details
     * Shares ownership information with the initial value of `owner`, but holds an unrelated and unmanaged pointer
     * `&to`. If this `shared_ptr` is the last of the group to go out of scope, it will call the stored deleter for
     * the object originally managed by `owner`. However, calling `get()` on this `shared_ptr` will always return a
     * copy of `&to`.
     *
     * It is the responsibility of the programmer to make sure that this ptr remains valid as long as this
     * `shared_ptr` exists, such as in the typical use cases where `to` is a member of the object managed by `owner`
     * or is an alias (e.g., downcast) of `owner.get()`.
     *
     * To reduce error proneness while using `aui::ptr::alias`, it is recommended to use `AUI_PTR_ALIAS` macro
     * instead, which semantically restricts usage of `aui::ptr::alias` to the fields of `owner`.
     */
    template<typename Owner, typename To>
    static auto alias(const _<Owner>& owner, To& to) -> _<To> {
        return std::shared_ptr<To>(owner, &to);
    }
};

template<typename T>
Arc<T> ptr::manage_shared(T* raw) {
    return Arc<T>(raw, std::nullopt);
}

template<typename T>
Arc<T> ptr::fake_shared(T* raw) {
    return Arc<T>(std::shared_ptr<void>{}, raw);
}

template<typename T, typename Deleter>
Arc<T> ptr::manage_shared(T* raw, Deleter deleter) {
    return Arc<T>(raw, deleter);
}

}

/**
 * @brief An std::shared_ptr with AUI extensions.
 * @brief Constructs an alias shared_ptr.
 * @param owner the shared_ptr to share ownership information with
 * @param field the owner's field name
 * @details
 * Shares ownership information with the initial value of `owner`, but holds a pointer to field whose name is specified
 * by `field`. If this shared_ptr is the last of the group to go out of scope, it will call the stored deleter for the
 * object originally managed by `owner`. However, calling `get()` on this `shared_ptr` will always return a copy of
 * pointer to the field.
 *
 * ```cpp
 * _<AView> minimalCheckBox(_<AProperty<bool>> state) {
 *    // lifetime is managed by _<State> in the outer scope, however,
 *    // the bool field is all we need.
 *    return CheckBox { .value = AUI_REACT(*state), ... };
 * }
 *
 * AUI_ENTRY {
 *   auto window = _new<AWindow>("Checkbox", 300_dp, 100_dp);
 *   _<State> state = _new<State>();
 *   window->setContents(
 *      Vertical {
 *         minimalCheckBox(AUI_PTR_ALIAS(state, checked)),
 *      }
 *   );
 *   window->show();
 *   return 0;
 * }
 * ```
 *
 * This macro enable developers to create `shared_ptr` that manage the lifetime of a parent object while directly
 * referencing a specific member or sub-object. This enhances flexibility in managing object ownership where a component
 * might only need a pointer to a specific property within a larger state object, as demonstrated by the example above.
 */
#define AUI_PTR_ALIAS(owner, field) aui::ptr::alias(owner, owner->field)

template<typename TO, typename FROM>
inline TO* _cast(const _unique<FROM>& object)
{
    return dynamic_cast<TO*>(object.get());
}

template<typename TO, typename FROM>
inline AArc<TO> _cast(const AArc<FROM>& object)
{
    return std::dynamic_pointer_cast<TO, FROM>(object);
}

template<typename TO, typename FROM>
inline AArc<TO> _cast(AArc<FROM>&& object)
{
    return std::dynamic_pointer_cast<TO, FROM>(std::move(object));
}

template<typename TO, typename FROM>
inline AArc<TO> _cast(const std::shared_ptr<FROM>& object)
{
    return std::dynamic_pointer_cast<TO, FROM>(object);
}


template<typename TO, typename FROM>
inline AArc<TO> _cast(std::shared_ptr<FROM>&& object)
{
    return std::dynamic_pointer_cast<TO, FROM>(std::move(object));
}

/**
 * @brief nullsafe call (see examples).
 * @ingroup useful_macros
 *
 * <table>
 *   <tr>
 *     <td>without</td>
 *     <td>with</td>
 *   </tr>
 *   <tr>
 *     <td>
 *       ```cpp
 *       if (getAnimator()) getAnimator()->postRender(this);
 *       ```
 *     </td>
 *     <td>
 *       ```cpp
 *       AUI_NULLSAFE(getAnimator())->postRender(this);
 *       ```
 *     </td>
 *   </tr>
 * </table>
 *
 * which is shorter, avoids code duplication and calls <code>getAnimator()</code> only once because <code>AUI_NULLSAFE</code> expands to:
 *
 * ```cpp
 * if (auto& _tmp = (getAnimator())) _tmp->postRender(this);
 * ```
 *
 * Since `AUI_NULLSAFE` is a macro that expands to `if`, you can use `else` keyword:
 *
 * ```cpp
 * AUI_NULLSAFE(getWindow())->flagRedraw(); else aui::logger().info("Window is null!");
 * ```
 *
 * and even combine multiple `AUI_NULLSAFE` statements:
 *
 * ```cpp
 * AUI_NULLSAFE(getWindow())->flagRedraw(); else AUI_NULLSAFE(ASurface::current())->flagRedraw();
 * ```
 */
#define AUI_NULLSAFE(s) if(decltype(auto) _tmp = (s))_tmp
