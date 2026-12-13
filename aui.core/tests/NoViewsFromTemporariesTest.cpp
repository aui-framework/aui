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
#include <AUI/Common/AString.h>
#include <AUI/Common/AStringVector.h>
#include <AUI/Common/AByteBuffer.h>
#include <AUI/Common/AMap.h>
#include <AUI/Common/ADeque.h>
#include <AUI/IO/APath.h>

// A view or a reference returned by an owning type must not outlive the full expression of its owner. A temporary
// owner dies at that semicolon, so the rvalue overloads of view-returning members are deleted (fix/
// no-views-from-temporaries). These calls on temporaries do not compile - a deleted function is a hard error even in
// a requires-expression, so the negative cases cannot be asserted statically here; they are documented verbatim:
//
//   AString(" x ").trim();
//   AString(" x ").trimLeft();
//   AString(" x ").trimRight();
//   AString(" x ").trim('_');
//   AString(" x ").trim(" \t");
//   AString(" x ").substr(1);
//   AString(" x ").view();
//   AString(" x ").utf8();
//   AStringVector{ "x" }.first();
//   AStringVector{ "x" }.last();
//   AStringVector{ "x" }.front();
//   AStringVector{ "x" }.back();
//   AStringVector{ "x" }[0];
//   AVector<int>{ 1, 2 }.at(0);
//   AVector<bool>{ true }[0];
//   ADeque<int>{ 1, 2 }.first();
//   AMap<AString, int>().at("k");
//   AMap<AString, int>()["k"];
//   AByteBuffer::fromString("x").slice(1);
//   APath("/tmp/x").extension();
//   APath("/tmp/x").view();
//   APath("/tmp/x").string();
//
// Each of them reports `use of deleted function`. Deliberately still legal (consumed within the same expression):
// the implicit conversions operator AStringView()/operator AByteBufferView(), begin()/end()/data() on rvalues, and
// range pipelines over temporaries.
TEST(NoViewsFromTemporaries, LvalueOwnersAndSameExpressionConsumptionKeepWorking) {
    // lvalue owners keep working
    AString s = " x ";
    EXPECT_EQ(s.trim(), "x");
    EXPECT_EQ(s.substr(1), "x ");
    EXPECT_EQ(s.utf8().length(), 3u);

    AStringVector v = AString("a b").split(' ');
    EXPECT_EQ(v.first(), AString("a"));
    EXPECT_EQ(v.last(), AString("b"));
    EXPECT_EQ(v[0], AString("a"));
    EXPECT_EQ(v.front(), AString("a"));
    EXPECT_EQ(v.back(), AString("b"));
    EXPECT_EQ(v.at(0), AString("a"));

    AVector<bool> flags(2, false);
    flags[0] = true;
    EXPECT_TRUE(flags[0]);

    // consuming within the same expression stays legal: copies from a named owner, comparisons, pipelines,
    // conversions
    AString copy = s.trim();
    EXPECT_EQ(copy, "x");
    const AString trimmed = s.trim();
    EXPECT_TRUE(AStringView(trimmed) == "x");
    AByteBufferView bufferConversion = AByteBuffer::fromString("hello");
    EXPECT_EQ(bufferConversion.size(), 5u);
    AStringView conversion = trimmed;
    EXPECT_EQ(conversion, "x");

    int sum = 0;
    for (int x : AVector<int>{ 1, 2, 3 }) {
        sum += x;
    }
    EXPECT_EQ(sum, 6);
}
