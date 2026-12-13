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
#include <queue>
#include <AUI/Core.h>
#include <AUI/Traits/containers.h>


/**
 * @brief A std::queue with AUI extensions.
 * @ingroup core
 */
template <class StoredType>
class AQueue : public std::queue<StoredType>
{
	using super = std::queue<StoredType>;
public:
    // Element accessors of std::queue return references into the queue; the deleted rvalue overloads prevent a
    // reference into a temporary queue (destroyed at the end of the full expression).
    StoredType& front() & { return super::front(); }
    const StoredType& front() const& { return super::front(); }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& front() && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& front() const&& = delete;

    StoredType& back() & { return super::back(); }
    const StoredType& back() const& { return super::back(); }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    StoredType& back() && = delete;

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const StoredType& back() const&& = delete;

    /**
     * Removes all occurrences of <code>item</code>.
     * @param item element to remove.
     */
    void removeAll(const StoredType& item) noexcept
    {
        aui::container::remove_all(*this, item);
    }

    /**
     * Removes first occurrence of <code>item</code>.
     * @param item element to remove.
     */
    void removeFirst(const StoredType& item) noexcept
    {
        aui::container::remove_first(*this, item);
    }


	AQueue<StoredType>& operator<<(const StoredType& rhs)
	{
		super::push(rhs);
		return *this;
	}


	AQueue<StoredType>& operator<<(StoredType&& rhs)
	{
		super::push(std::move(rhs));
		return *this;
	}

    /**
     * @return true if container contains an element, false otherwise.
     */
    bool contains(const StoredType& value) const noexcept {
        return aui::container::contains(*this, value);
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
     * @brief Pops the element and returns it. If queue is empty, the result of <code>factory()</code> returned.
     * The result of <code>factory()</code> is never added to the queue.
     * @return result of <code>front()</code> if not empty; result of <code>factory()</code> otherwise
     */
    template<typename Factory>
    [[nodiscard]]
    StoredType popOrGenerate(Factory factory) noexcept(noexcept(factory())) {
        if (super::empty()) {
            return factory();
        }
        auto v = std::move(super::front());
        super::pop();
        return v;
    }
};
