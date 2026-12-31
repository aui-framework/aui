/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <gtest/gtest.h>
#include <AUI/Platform/AProcess.h>
#include <AUI/Util/kAUI.h>
#include <cstdlib>

#if AUI_PLATFORM_WIN
TEST(ProcessEnvironmentLookup, PreservesUnsetEmptyAndUnicodeValues) {
    const AString name = "AUI_TEST_ENVIRONMENT_变量";
    const auto wideName = aui::win32::toWchar(name);
    const auto previous = AProcess::getEnvironmentVariable(name);
    AUI_DEFER {
        SetEnvironmentVariableW(wideName.c_str(), previous ? aui::win32::toWchar(*previous).c_str() : nullptr);
    };

    ASSERT_TRUE(SetEnvironmentVariableW(wideName.c_str(), L"Ж你好🙂"));
    const auto value = AProcess::getEnvironmentVariable(name);
    ASSERT_TRUE(value);
    EXPECT_EQ(*value, "Ж你好🙂");

    ASSERT_TRUE(SetEnvironmentVariableW(wideName.c_str(), L""));
    const auto empty = AProcess::getEnvironmentVariable(name);
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
    EXPECT_EQ(*value, "Ж你好🙂");

    ASSERT_TRUE(SetEnvironmentVariableW(wideName.c_str(), nullptr));
    EXPECT_FALSE(AProcess::getEnvironmentVariable(name));
}
#else
TEST(ProcessEnvironmentLookup, PreservesUnsetEmptyAndUtf8Values) {
    const AString name = "AUI_TEST_ENVIRONMENT_VALUE";
    const auto previous = AProcess::getEnvironmentVariable(name);
    AUI_DEFER {
        if (previous) {
            setenv(name.c_str(), previous->c_str(), 1);
        } else {
            unsetenv(name.c_str());
        }
    };

    ASSERT_EQ(unsetenv(name.c_str()), 0);
    EXPECT_FALSE(AProcess::getEnvironmentVariable(name));

    ASSERT_EQ(setenv(name.c_str(), "", 1), 0);
    const auto empty = AProcess::getEnvironmentVariable(name);
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());

    ASSERT_EQ(setenv(name.c_str(), "你好", 1), 0);
    const auto utf8 = AProcess::getEnvironmentVariable(name);
    ASSERT_TRUE(utf8);
    EXPECT_EQ(*utf8, "你好");
    ASSERT_EQ(setenv(name.c_str(), "changed", 1), 0);
    EXPECT_EQ(*utf8, "你好");
    const auto changed = AProcess::getEnvironmentVariable(name);
    ASSERT_TRUE(changed);
    EXPECT_EQ(*changed, "changed");
}
#endif
