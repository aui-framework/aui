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
#include <AUI/Platform/AProcess.h>
#include <AUI/Util/kAUI.h>
#include <cstdlib>

#if !AUI_PLATFORM_WIN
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
