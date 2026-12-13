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

#include <AUI/Core.h>
#include <vector>
#include <cassert>
#include "SharedPtrTypes.h"
#include <algorithm>
#include <ostream>
#include "ASet.h"
#include <AUI/Traits/containers.h>
#include <AUI/Traits/iterators.h>
#include "AUI/Traits/bit.h"
#include "AContainerPrototypes.h"
#include "AUI/Traits/concepts.h"
#include <concepts>


namespace aui::impl {
    API_AUI_CORE void outOfBoundsException();
}

/**
 * @brief An std::vector with AUI extensions.
 * @ingroup core
 * @details
 * `AVector` inherits `std::vector`, so it can be used wherever `std::vector` is expected, and adds shortcuts for
 * the operations that otherwise require the erase-remove idiom or an explicit loop.
 *
 * ## Adding elements
 * `operator<<` appends a value or all elements of another container and can be chained:
 * ```cpp
 * AVector<int> v = { 1, 2 };
 * v << 3 << 4;                  // { 1, 2, 3, 4 }
 * v << AVector<int>{ 5, 6 };    // { 1, 2, 3, 4, 5, 6 }
 * v.insertAll(otherContainer);  // same, with an optional position
 * ```
 *
 * ## Searching and removing
 * ```cpp
 * AVector<AString> names = { "Alice", "Bob", "Carol", "Bob" };
 * names.contains("Bob");                          // true
 * AOptional<size_t> index = names.indexOf("Bob"); // 1
 * names.removeFirst("Bob");                       // removes only the first one
 * names.removeAll("Bob");                         // removes the rest
 * names.removeIf([](const AString& s) { return s.startsWith("C"); });
 * names.removeAt(0);
 * ```
 * `findIf` returns a pointer to the first element matching a predicate or `nullptr`.
 *
 * ## Transforming
 * `map` produces a new vector of transformed elements, `filter` keeps the elements matching a predicate, `toMap`
 * builds an [AMap] and `toSet` an [ASet]:
 * ```cpp
 * AVector<int> numbers = { 1, 2, 3, 4 };
 * auto squares = numbers.map([](int i) { return i * i; });                      // { 1, 4, 9, 16 }
 * auto even = numbers.filter([](int i) { return i % 2 == 0; });                 // { 2, 4 }
 * auto strings = numbers.map([](int i) { return AString::number(i); });         // AVector<AString>
 * ```
 *
 * ## Accessing
 * `first()` and `last()` return references to the boundary elements (asserting that the vector is not empty), and
 * `at()` throws an AUI exception instead of invoking undefined behaviour when the index is out of range.
 */
template <class StoredType, class Allocator>
class AVector: public std::vector<StoredType, Allocator>
{
protected:
	using super = std::vector<StoredType, Allocator>;
	using self = AVector<StoredType, Allocator>;

public:
    using super::super;
    using iterator = typename super::iterator;

    template<typename Iterator>
    explicit AVector(aui::range<Iterator> range): AVector(range.begin(), range.end()) {}

    AVector(std::vector<StoredType, Allocator>&& rhs) noexcept: super(std::move(rhs)) {}


    /**
     * Inserts all values of the specified container to the end.
     * @tparam OtherContainer other container type.
     * @param c other container
     * @return iterator pointing to the first element inserted.
     */
    template<typename OtherContainer>
    iterator insertAll(const OtherContainer& c) noexcept {
        return insertAll(super::end(), c);
    }


    /**
     * Inserts all values of the specified container to the end.
     * @tparam OtherContainer other container type.
     * @param c other container
     * @return iterator pointing to the first element inserted.
     */
    template<typename OtherContainer>
    iterator insertAll(OtherContainer&& c) noexcept {
        return insertAll(super::end(), std::forward<OtherContainer>(c));
    }


    /**
     * Inserts all values of the specified container.
     * @tparam OtherContainer other container type.
     * @param at position to insert at.
     * @param c other container
     * @return iterator pointing to the first element inserted.
     */
    template<typename OtherContainer>
    iterator insertAll(iterator at, const OtherContainer& c) noexcept {
        return super::insert(at, std::begin(c), std::end(c));
    }


    /**
     * Inserts all values of the specified container.
     * @tparam OtherContainer other container type.
     * @param at position to insert at.
     * @param c other container
     * @return iterator pointing to the first element inserted.
     */
    template<typename OtherContainer>
    iterator insertAll(iterator at, OtherContainer&& c) noexcept {
        return super::insert(at, std::make_move_iterator(c.begin()), std::make_move_iterator(c.end()));
    }


    /**
     * Removes all occurrences of <code>item</code>.
     * @param item element to remove.
     */
    void removeAll(const StoredType& item) noexcept
    {
        aui::container::remove_all(*this, item);
    }

    /**
     * Removes all occurrences of <code>item</code> with specified projection.
     * @param item element to remove.
     * @param projection callable that transforms <code>const StoredType&</code> to <code>const T&</code>. Can be any
     *        operator() cappable object, including lambda and pointer-to-member.
     */
    template<typename T, aui::mapper<const StoredType&, const T&> Projection>
    void removeAll(const T& item, Projection projection) noexcept
    {
        aui::container::remove_all(*this, item, projection);
    }

    /**
     * Removes first occurrence of <code>item</code>.
     * @param item element to remove.
     * @return If the item is removed, it's index returned.
     */
    AOptional<std::size_t> removeFirst(const StoredType& item) noexcept
    {
        return aui::container::remove_first(*this, item);
    }


    /**
     * @return true if <code>c</code> container is a subset of this container, false otherwise.
     */
    template<typename OtherContainer>
    bool isSubsetOf(const OtherContainer& c) const noexcept
    {
        return aui::container::is_subset(*this, c);
    }

    /**
     * @return true if container contains an element, false otherwise.
     */
    bool contains(const StoredType& value) const noexcept {
        return aui::container::contains(*this, value);
    }

    [[nodiscard]]
    std::size_t sizeInBytes() const noexcept {
        return super::size() * sizeof(StoredType);
    }

    [[nodiscard]]
    StoredType& at(std::size_t index) & {
        if (index >= super::size()) {
            aui::impl::outOfBoundsException();
        }
        return super::operator[](index);
    }

    [[nodiscard]]
    const StoredType& at(std::size_t index) const& {
        if (index >= super::size()) {
            aui::impl::outOfBoundsException();
        }
        return super::operator[](index);
    }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& at(std::size_t index) && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& at(std::size_t index) const&& = delete;


    // std::vector's element accessors return references into the vector; the rvalue overloads below are deleted so
    // that a reference into a temporary container (destroyed at the end of the full expression) does not compile.
    // begin()/end()/data() are intentionally left available on rvalues: iterators and pointers are consumed by
    // algorithms and range pipelines within the same expression.
    // decltype(auto) keeps std::vector<bool>'s proxy reference intact
    decltype(auto) front() & noexcept { return super::front(); }
    decltype(auto) front() const& noexcept { return super::front(); }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& front() && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& front() const&& = delete;

    decltype(auto) back() & noexcept { return super::back(); }
    decltype(auto) back() const& noexcept { return super::back(); }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& back() && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& back() const&& = delete;

    decltype(auto) operator[](typename super::size_type index) & noexcept { return super::operator[](index); }
    decltype(auto) operator[](typename super::size_type index) const& noexcept { return super::operator[](index); }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& operator[](typename super::size_type index) && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& operator[](typename super::size_type index) const&& = delete;


    /**
     * Shortcut to <code>push_back</code>.
     * @param rhs value to push
     * @return self
     */
    self& operator<<(const StoredType& rhs) noexcept
    {
        super::push_back(rhs);
        return *this;
    }

    /**
     * Shortcut to <code>push_back</code>.
     * @param rhs value to push
     * @return self
     */
    self& operator<<(StoredType&& rhs) noexcept
    {
        super::push_back(std::move(rhs));
        return *this;
    }

    /**
     * Shortcut to <code>insertAll</code>.
     * @param c container to push
     * @return self
     */
    template<typename OtherContainer, std::enable_if_t<!std::is_convertible_v<OtherContainer, StoredType>, bool> = true>
    self& operator<<(const OtherContainer& c) noexcept
    {
        insertAll(c);
        return *this;
    }

    /**
     * Shortcut to <code>insertAll</code>.
     * @param c container to push
     * @return self
     */
    template<typename OtherContainer, std::enable_if_t<!std::is_convertible_v<OtherContainer, StoredType>, bool> = true>
    self& operator<<(OtherContainer&& c) noexcept
    {
        insertAll(std::forward<OtherContainer>(c));
        return *this;
    }


    /**
     * <dl>
     *   <dt><b>Sneaky assertions</b></dt>
     *   <dd>Container is not empty.</dd>
     * </dl>
     * @return the first element.
     */
    [[nodiscard]]
    StoredType& first() & noexcept
    {
        AUI_ASSERTX(!super::empty(), "empty container could not have the first element");
        return super::front();
    }

    /**
     * <dl>
     *   <dt><b>Sneaky assertions</b></dt>
     *   <dd>Container is not empty.</dd>
     * </dl>
     * @return the first element.
     */
    [[nodiscard]]
    const StoredType& first() const& noexcept
    {
        AUI_ASSERTX(!super::empty(), "empty container could not have the first element");
        return super::front();
    }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& first() && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& first() const&& = delete;

    /**
     * <dl>
     *   <dt><b>Sneaky assertions</b></dt>
     *   <dd>Container is not empty.</dd>
     * </dl>
     * @return the last element.
     */
    [[nodiscard]]
    StoredType& last() & noexcept
    {
        AUI_ASSERTX(!super::empty(), "empty container could not have the last element");
        return super::back();
    }

    /**
     * <dl>
     *   <dt><b>Sneaky assertions</b></dt>
     *   <dd>Container is not empty.</dd>
     * </dl>
     * @return the last element.
     */
    [[nodiscard]]
    const StoredType& last() const& noexcept
    {
        AUI_ASSERTX(!super::empty(), "empty container could not have the last element");
        return super::back();
    }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& last() && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& last() const&& = delete;

    /**
     * @param value element to find.
     * @return index of the specified element. If element is not found, std::nullopt is returned.
     */
    [[nodiscard]]
    [[nodiscard]]
    AOptional<size_t> indexOf(const StoredType& value) const noexcept
    {
        return aui::container::index_of(*this, value);
    }


    AVector<StoredType>& sort() noexcept {
        std::sort(super::begin(), super::end());
        return *this;
    }

    template<typename Comparator>
    AVector<StoredType>& sort(Comparator&& comparator) noexcept {
        std::sort(super::begin(), super::end(), std::forward<Comparator>(comparator));
        return *this;
    }

    /**
     * @brief Finds element by predicate
     * @param predicate predicate
     * @return Pointer to the value on which the predicate returned true, nullptr otherwise
     */
    template<aui::predicate<StoredType> Predicate>
    [[nodiscard]]
    StoredType* findIf(Predicate&& predicate) noexcept
    {
        if (auto i = std::find_if(super::begin(), super::end(), std::forward<Predicate>(predicate)); i != super::end()) {
            return &*i;
        }
        return nullptr;
    }


    /**
     * Removes element at the specified index.
     * <dl>
     *   <dt><b>Sneaky assertions</b></dt>
     *   <dd><code>index</code> points to the existing element.</dd>
     * </dl>
     * @param index index of the element.
     */
    void removeAt(size_t index) noexcept
    {
        aui::container::remove_at(*this, index);
    }

    /**
     * Removes element if `predicate(container[i]) == true`.
     * @param predicate predicate
     */
    template<aui::predicate<StoredType> Predicate>
    void removeIf(Predicate&& predicate) noexcept
    {
        super::erase(std::remove_if(super::begin(), super::end(), std::forward<Predicate>(predicate)), super::end());
    }

    /**
     * Removes only the first element if `predicate(container[i]) == true`.
     * @param predicate predicate
     */
    template<aui::predicate<StoredType> Predicate>
    void removeIfFirst(Predicate&& predicate) noexcept
    {
        auto i = std::find_if(super::begin(), super::end(), std::forward<Predicate>(predicate));
        if (i == super::end()) {
            return;
        }
        super::erase(i);
    }

    template<aui::mapper<std::size_t, StoredType> Callable>
    [[nodiscard]]
    inline static AVector<StoredType, Allocator> generate(size_t size, Callable&& callable) noexcept {
        AVector<StoredType, Allocator> s;
        s.reserve(size);
        for (size_t i = 0; i < size; ++i) {
            s << callable(i);
        }
        return s;
    }

    [[nodiscard]]
    ASet<StoredType> toSet() const noexcept {
        return ASet<StoredType>(super::begin(), super::end());
    }

    /**
     * @brief Constructs a new vector of transformed items of the range.
     * @param range items to transform from.
     * @param transformer transformer function.
     * @return A new vector.
     */
    template<aui::incrementable Iterator, aui::invocable<decltype(*std::declval<Iterator>())> UnaryOperation>
    [[nodiscard]]
    static auto fromRange(aui::range<Iterator> range, UnaryOperation&& transformer) -> AVector<decltype(transformer(range.first()))> {
        AVector<decltype(transformer(range.first()))> result;
        result.reserve(range.size());
        std::transform(range.begin(), range.end(), std::back_inserter(result), std::forward<UnaryOperation>(transformer));
        return result;
    }

    template<aui::invocable<StoredType&> UnaryOperation>
    [[nodiscard]]
    auto map(UnaryOperation&& transformer) -> AVector<decltype(transformer(std::declval<StoredType&>()))> {
        AVector<decltype(transformer(std::declval<StoredType&>()))> result;
        result.reserve(super::size());
        std::transform(super::begin(), super::end(), std::back_inserter(result), std::forward<UnaryOperation>(transformer));
        return result;
    }

    template<aui::invocable<const StoredType&> UnaryOperation>
    [[nodiscard]]
    auto map(UnaryOperation&& transformer) const -> AVector<decltype(transformer(std::declval<StoredType>()))> {
        AVector<decltype(transformer(std::declval<StoredType>()))> result;
        result.reserve(super::size());
        std::transform(super::begin(), super::end(), std::back_inserter(result), std::forward<UnaryOperation>(transformer));
        return result;
    }

    template<aui::invocable<const StoredType&> UnaryOperation>
    [[nodiscard]]
    auto toMap(UnaryOperation&& transformer) const -> AMap<decltype(transformer(std::declval<StoredType>()).first),
                                                           decltype(transformer(std::declval<StoredType>()).second)> {
        return aui::container::to_map(super::begin(), super::end(), transformer);
    }

    template<aui::invocable<StoredType&> UnaryOperation>
    [[nodiscard]]
    auto toMap(UnaryOperation&& transformer) -> AMap<decltype(transformer(std::declval<StoredType>()).first),
                                                     decltype(transformer(std::declval<StoredType>()).second)> {
        return aui::container::to_map(super::begin(), super::end(), transformer);
    }

    template<aui::predicate<const StoredType&> Predicate>
    [[nodiscard]]
    self filter(Predicate&& predicate) {
        self result;
        result.reserve(super::size());
        for (const auto& element : *this) {
            if (predicate(element)) {
                result.push_back(element);
            }
        }
        return result;
    }
};


template<typename T>
inline std::ostream& operator<<(std::ostream& o, const AVector<T>& v) {
    if (v.empty()) {
        o << "[empty]";
    } else {
        o << "[ " << v.first();
        for (auto it = v.begin() + 1; it != v.end(); ++it) {
            o << ", " << *it;
        }
        o << " ]";
    }

    return o;
}

