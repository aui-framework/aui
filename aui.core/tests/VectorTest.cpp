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
#include <AUI/Common/AVector.h>
#include <AUI/Common/AString.h>

TEST(Vector, InsertAllCopiesLvalue) {
    AVector<AString> source = { "first", "second" };
    const auto expected = source;
    AVector<AString> destination;
    destination.insertAll(source);
    EXPECT_EQ(source, expected);
    EXPECT_EQ(destination, expected);

    destination.insertAll(destination.begin() + 1, source);
    EXPECT_EQ(source, expected);
    EXPECT_EQ(destination, (AVector<AString> { "first", "first", "second", "second" }));

    destination.clear();
    destination << source;
    EXPECT_EQ(source, expected);
    EXPECT_EQ(destination, expected);
}

TEST(Vector, InsertAllMovesRvalue) {
    AVector<std::unique_ptr<int>> source;
    source.push_back(std::make_unique<int>(42));
    AVector<std::unique_ptr<int>> destination;
    destination.insertAll(std::move(source));
    ASSERT_EQ(destination.size(), 1);
    EXPECT_EQ(*destination.first(), 42);
    EXPECT_EQ(source.first(), nullptr);
}
