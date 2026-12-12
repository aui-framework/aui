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
#include <AUI/Platform/AImeConnection.h>

namespace {
using Style = AImeConnection::Span::Style;

std::vector<std::tuple<size_t, size_t, Style>> spans(const AImeConnection::Preedit& preedit) {
    std::vector<std::tuple<size_t, size_t, Style>> result;
    for (const auto& span : preedit.spans) {
        result.emplace_back(span.begin, span.end, span.style);
    }
    return result;
}
}   // namespace

TEST(AImeConnection, PreeditWithoutTargetIsUnderlined) {
    const auto preedit = AImeConnection::preeditFromUtf16(u"nihao", 5, 5, 5);
    EXPECT_EQ(preedit.text, U"nihao");
    EXPECT_EQ(preedit.cursor, 5u);
    EXPECT_EQ(spans(preedit), (decltype(spans(preedit)) { { 0, 5, Style::UNDERLINE } }));
}

TEST(AImeConnection, TargetClauseIsSelected) {
    // Japanese conversion: the middle clause is being converted
    const auto preedit = AImeConnection::preeditFromUtf16(u"わたしはがくせい", 4, 3, 4);
    EXPECT_EQ(preedit.cursor, 4u);
    EXPECT_EQ(
        spans(preedit),
        (decltype(spans(preedit)) {
            { 0, 3, Style::UNDERLINE },
            { 3, 4, Style::SELECTED },
            { 4, 8, Style::UNDERLINE },
        }));
}

TEST(AImeConnection, Utf16OffsetsBecomeCodePoints) {
    // U+1F44B takes two UTF-16 units
    const auto preedit = AImeConnection::preeditFromUtf16(u"a\U0001F44Bb", 3, 1, 3);
    EXPECT_EQ(preedit.text, U"a\U0001F44Bb");
    EXPECT_EQ(preedit.cursor, 2u);
    EXPECT_EQ(
        spans(preedit),
        (decltype(spans(preedit)) {
            { 0, 1, Style::UNDERLINE },
            { 1, 2, Style::SELECTED },
            { 2, 3, Style::UNDERLINE },
        }));
}

TEST(AImeConnection, OffsetsAreClampedToCodePoints) {
    // inside the surrogate pair and past the end
    const auto preedit = AImeConnection::preeditFromUtf16(u"\U0001F44Bx", 1, 1, 10);
    EXPECT_EQ(preedit.cursor, 0u);
    EXPECT_EQ(spans(preedit), (decltype(spans(preedit)) { { 0, 2, Style::SELECTED } }));
}

TEST(AImeConnection, UnpairedSurrogateIsReplaced) {
    const char16_t text[] = { u'a', char16_t(0xD83D), u'b' };
    const auto preedit = AImeConnection::preeditFromUtf16({ text, 3 }, 3, 3, 3);
    EXPECT_EQ(preedit.text, U"a\uFFFDb");
    EXPECT_EQ(preedit.cursor, 3u);
}

TEST(AImeConnection, EmptyPreedit) {
    const auto preedit = AImeConnection::preeditFromUtf16(u"", 0, 0, 0);
    EXPECT_TRUE(preedit.text.empty());
    EXPECT_TRUE(preedit.spans.empty());
}
