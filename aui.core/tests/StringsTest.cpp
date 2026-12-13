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

//
// Created by alex2 on 30.08.2020.
//

#include <gtest/gtest.h>
#include <AUI/Common/AString.h>
#include <AUI/Common/AStringVector.h>


TEST(Strings, ToInt) {
    // [core_str_to_int]
    EXPECT_EQ("123"_as.toInt(), 123);
    EXPECT_EQ("0"_as.toInt(), 0);
    EXPECT_EQ("-251"_as.toInt(), -251);
    EXPECT_EQ("123abs"_as.toInt(), std::nullopt);
    EXPECT_EQ("1a23"_as.toInt(), std::nullopt);
    EXPECT_EQ("a123"_as.toInt(), std::nullopt);
    EXPECT_EQ("0x"_as.toInt(), 0);
    EXPECT_EQ("0x123"_as.toInt(), 0x123);
    EXPECT_EQ("0xabcdef"_as.toInt(), 0xabcdef);
    EXPECT_EQ("0xabcdef123456"_as.toInt(), std::nullopt); // overflow
    EXPECT_EQ("123456214214"_as.toInt(), std::nullopt); // overflow
    // [core_str_to_int]
}

TEST(Strings, ToUInt) {
    EXPECT_EQ("123"_as.toUInt(), 123);
    EXPECT_EQ("123abs"_as.toUInt(), std::nullopt);
    EXPECT_EQ("1a23"_as.toUInt(), std::nullopt);
    EXPECT_EQ("a123"_as.toUInt(), std::nullopt);
}

TEST(Strings, ToFloat) {
    constexpr float ABS_ERROR = 0.01;

    EXPECT_NEAR("123"_as.toFloat().valueOr(0), 123, ABS_ERROR);
    EXPECT_NEAR("123.456"_as.toFloat().valueOr(0), 123.456, ABS_ERROR);
    EXPECT_NEAR("-123.456"_as.toFloat().valueOr(0), -123.456, ABS_ERROR);
    EXPECT_NEAR("-0.0"_as.toFloat().valueOr(99999), 0, ABS_ERROR);
    EXPECT_EQ("123abs"_as.toUInt(), std::nullopt);
    EXPECT_EQ("1a23"_as.toUInt(), std::nullopt);
    EXPECT_EQ("a123"_as.toUInt(), std::nullopt);
}

TEST(Strings, Uppercase1) {
    // [core_str_case]
    EXPECT_EQ("a"_as.uppercase(), "A"); // ascii
    EXPECT_EQ("å"_au8.uppercase(), "Å"); // unicode
    // [core_str_case]
}

TEST(Strings, Uppercase2) {
    EXPECT_EQ("àáâäǎæãāăą ŵëþűųǐíïıįğ çżð"_au8.uppercase(), "ÀÁÂÄǍÆÃĀĂĄ ŴËÞŰŲǏÍÏİĮĞ ÇŻÐ");
}

TEST(Strings, Downcase1) {
    EXPECT_EQ("A"_as.lowercase(), "a"); // ascii
    EXPECT_EQ("Å"_au8.lowercase(), "å"); // unicode
}

TEST(Strings, DowncaseUtf8) {
    // ascii behaviour is unchanged
    EXPECT_EQ("Hello World 123!@#"_as.lowercase(), "hello world 123!@#");
    EXPECT_EQ("MIXED cAsE"_as.lowercase(), "mixed case");
    // cyrillic, including Ё - the only Cyrillic capital outside А-Я
    EXPECT_EQ("ПРИВЕТ МИР"_as.lowercase(), "привет мир");
    EXPECT_EQ("ЁЖИК"_as.lowercase(), "ёжик");
    EXPECT_EQ("ёжик"_as.lowercase(), "ёжик");
    // mixed scripts; emoji and CJK are kept intact
    EXPECT_EQ("Привет, Ёлка! Å 123 🤡 嗨"_as.lowercase(), "привет, ёлка! å 123 🤡 嗨");
    EXPECT_EQ(""_as.lowercase(), "");

    // lowercasing edits bytes in place: the UTF-8 byte length is preserved
    AString s = "Привет, Ёлка! 🤡";
    EXPECT_EQ(s.lowercase().size(), s.size());
}

TEST(Strings, DowncaseInvalidUtf8) {
    // a trailing truncated multi-byte sequence must pass through unchanged: the case tables below assume
    // well-formed input, so invalid bytes are never fed to them. The long strings defeat the small string
    // optimisation so that sanitizers see the heap buffer.
    for (auto s : {
             AString("abc \xc3"),
             AString("abc \xe1\x80"),
             AString("abc \xf0"),
             AString("abc \xf0\x90"),
             AString("abc \xf0\x90\x80"),
             AString("abcdefghijklmnopqrstuvwxyz \xc3"),
             AString("abcdefghijklmnopqrstuvwxyz \xe1\x80"),
             AString("abcdefghijklmnopqrstuvwxyz \xf0"),
             AString("abcdefghijklmnopqrstuvwxyz \xf0\x90"),
             AString("abcdefghijklmnopqrstuvwxyz \xf0\x90\x80"),
         }) {
        EXPECT_EQ(s.lowercase(), s);
        EXPECT_EQ(s.uppercase(), s);
    }
    // stray continuation bytes are invalid UTF-8 as well
    AString stray = "abcdefghijklmnopqrstuvwxyz \x80";
    EXPECT_EQ(stray.lowercase(), stray);
    EXPECT_EQ(stray.uppercase(), stray);
}

TEST(Strings, ReplaceAll1) {
    // [core_str_replace]
    EXPECT_EQ("abcdef"_as.replaceAll("ab", "12"), "12cdef");
    // [core_str_replace]
}

TEST(Strings, ReplaceAll2) {
    EXPECT_EQ("abcdef"_as.replaceAll("ab", "1234"), "1234cdef");
}

TEST(Strings, ReplaceAll3) {
    EXPECT_EQ("abcdef"_as.replaceAll("abcd", "1"), "1ef");
}

TEST(Strings, ReplaceAll4) {
    EXPECT_EQ("abcdef"_as.replaceAll("abcd", ""), "ef");
}

TEST(Strings, ReplaceAll5) {
    EXPECT_EQ("abcdef"_as.replaceAll("b", "12"), "a12cdef");
}

TEST(Strings, ReplaceAll6) {
    EXPECT_EQ("abcdef"_as.replaceAll("b", "1234"), "a1234cdef");
}

TEST(Strings, ReplaceAll7) {
    EXPECT_EQ("abcdef"_as.replaceAll("bcd", "1"), "a1ef");
}

TEST(Strings, ReplaceAll8) {
    EXPECT_EQ("abcdef"_as.replaceAll("bcd", ""), "aef");
}

TEST(Strings, ReplaceAll9) {
    EXPECT_EQ("КуGКу"_as.replaceAll('G', U'🤡'), "Ку🤡Ку");
    EXPECT_EQ("КуGКу"_as.replacedAll('G', U'🤡'), "Ку🤡Ку");
}

TEST(Strings, ReplaceAll10) {
    EXPECT_EQ("Ку🤡Ку"_as.replaceAll(U'🤡', 'G'), "КуGКу");
    EXPECT_EQ("Ку🤡Ку"_as.replacedAll(U'🤡', 'G'), "КуGКу");
}

TEST(Strings, ReplaceAll11) {
    EXPECT_EQ("Ку🤡Ку"_as.replaceAll(U'🤡', U'👽'), "Ку👽Ку");
    EXPECT_EQ("Ку🤡Ку"_as.replacedAll(U'🤡', U'👽'), "Ку👽Ку");
}

TEST(Strings, RemoveAll1) {
    EXPECT_EQ("Ку🤡Ку"_as.removeAll(U'🤡'), "КуКу");
    EXPECT_EQ("Ку🤡Ку"_as.removedAll(U'🤡'), "КуКу");
}

TEST(Strings, Contains) {
    EXPECT_EQ(AUtf8View("Ку🤡Ку").contains(U'🤡'), true);
    EXPECT_EQ(AUtf8View("Ку🤡Ку").contains(U'👽'), false);
    EXPECT_EQ(AUtf8View("Ru letter: а").contains(U'a'), false);
    EXPECT_EQ(AUtf8View("En letter: a").contains(U'a'), true);
}

TEST(Strings, StartsWith) {
    // [core_str_starts_with]
    EXPECT_EQ(AUtf8View("Ку🤡Ку").startsWith(U'К'), true);
    EXPECT_EQ("Ку🤡Ку"_as.startsWith("Ку"), true); // russian letters

    EXPECT_EQ(AUtf8View("Ку🤡Ку").startsWith(U'K'), false);
    EXPECT_EQ("Ку🤡Ку"_as.startsWith("Ky"), false); // english letters
    // [core_str_starts_with]
}

TEST(Strings, EndsWith) {
    EXPECT_EQ(AUtf8View("Ку🤡Ку").endsWith(U'у'), true);
    EXPECT_EQ("Ку🤡Ку"_as.endsWith("Ку"), true); // russian letters

    EXPECT_EQ(AUtf8View("Ку🤡Ку").endsWith(U'y'), false);
    EXPECT_EQ("Ку🤡Ку"_as.endsWith("Ky"), false); // english letters
}

TEST(Strings, ClownUnicode) {
    EXPECT_EQ("🤡"_as, "🤡");
    EXPECT_EQ("🤡"_as.toStdString(), "🤡");
}

TEST(Strings, MultibyteErase) {
    auto s = "A🤡B"_as;
    s.erase(1, 4); // clown is 4 bytes width in UTF-8
    EXPECT_EQ(s, "AB");
    EXPECT_EQ(s.bytes().size(), 2);
}

TEST(Strings, MultibyteInsert) {
    // [core_str_insert]
    auto s = "AB"_as;
    s.insert(1, U'🤡');
    EXPECT_EQ(s, "A🤡B");
    EXPECT_EQ(s.bytes().size(), 6);
    // [core_str_insert]
}

TEST(Strings, Chinese) {
    // [core_str_length]
    EXPECT_EQ("嗨"_as, "嗨");
    EXPECT_EQ("嗨"_as.length(), 3);
    EXPECT_EQ(AUtf8View("嗨").length(), 1);
    EXPECT_EQ("嗨"_as.toStdString(), "嗨");
    // [core_str_length]
}

TEST(Strings, Utf8Iterators) {
    AString str("Привет, 🤡, Как твои дела?");

    EXPECT_EQ(*(str.utf8().begin() + 8), U'🤡');
    EXPECT_EQ((str.utf8().begin() + 9) - (str.utf8().begin() + 7), 2);
}

TEST(Strings, UtfEncoding) {
    // [core_str_encoding]
    AString str("Привет, 🤡, Как твои дела?");
    EXPECT_EQ(str.toUtf16(), u"Привет, 🤡, Как твои дела?");
    EXPECT_EQ(str.toUtf32(), U"Привет, 🤡, Как твои дела?");
    // [core_str_encoding]
}

TEST(Strings, Substr1) {
    AString str("Hello world");
    EXPECT_EQ(str.substr(0, 5), "Hello");
    EXPECT_EQ(str.substr(1), "ello world");
}

TEST(Strings, Substr2) {
    // [core_str_utf8_substr]
    AString str("🤡, как твои дела?");
    EXPECT_EQ(str.utf8().substr(0, 1), "🤡");
    EXPECT_EQ(str.utf8().substr(1), ", как твои дела?");
    EXPECT_EQ(str.utf8().substr(1, 3), ", к");
    // [core_str_utf8_substr]
}

TEST(Strings, TrimWhitespace) {
    // [core_str_trim_whitespace]
    EXPECT_EQ(AStringView("  a b  ").trim(), "a b");
    EXPECT_EQ(AStringView("\t a \r\n").trim(), "a");
    EXPECT_EQ(AStringView("\n a \n").trimLeft(), "a \n");
    EXPECT_EQ(AStringView("\n a \n").trimRight(), "\n a");
    // [core_str_trim_whitespace]
}

TEST(Strings, TrimWhitespaceOfProcessOutput) {
    // the last line of what a process printed: its output ends with a line break
    const AString out = "progress\n{\"ok\":true}\n";
    const AStringVector lines = out.trim().split('\n');
    EXPECT_EQ(lines.last(), "{\"ok\":true}");
    EXPECT_EQ(AStringView(" \t\r\n").trim(), "");
}

TEST(Strings, TrimSingleSymbol) {
    // [core_str_trim_single]
    EXPECT_EQ(AStringView("xxaxx").trim('x'), "a");
    // only the given symbol is removed
    EXPECT_EQ(AStringView("\t a \n").trim(' '), "\t a \n");
    // [core_str_trim_single]
}

TEST(Strings, TrimSet) {
    // [core_str_trim_set]
    EXPECT_EQ(AStringView("\t a b \r\n").trim(" \t\r\n"), "a b");
    EXPECT_EQ(AStringView("xyhixyx").trim("xy"), "hi");
    // [core_str_trim_set]
}

TEST(Strings, TrimSetOrderDoesNotMatter) {
    // the set is not a prefix/suffix: symbols are removed in any order and quantity
    EXPECT_EQ(AStringView("\n \t a \t \n").trim("\t\n "), "a");
    EXPECT_EQ(AStringView("\n \t a \t \n").trim(" \n\t"), "a");
}

TEST(Strings, TrimSetLeftRight) {
    EXPECT_EQ(AStringView("\t\n a \t\n").trimLeft(" \t\n"), "a \t\n");
    EXPECT_EQ(AStringView("\t\n a \t\n").trimRight(" \t\n"), "\t\n a");
}

TEST(Strings, TrimSetEdgeCases) {
    EXPECT_EQ(AStringView("").trim(" \t"), "");
    EXPECT_EQ(AStringView(" \t \t").trim(" \t"), "");
    EXPECT_EQ(AStringView("abc").trim(" \t"), "abc");
    // empty set removes nothing
    EXPECT_EQ(AStringView("  a  ").trim(AStringView("")), "  a  ");
    // inner symbols are untouched
    EXPECT_EQ(AStringView(" a  b ").trim(" "), "a  b");
}

TEST(Strings, TrimSetUnicode) {
    EXPECT_EQ(AStringView("🤡 привет 🤡").trim("🤡 "), "привет");
    EXPECT_EQ(AStringView("ёёпривет!ё").trim("ё!"), "привет");
}
