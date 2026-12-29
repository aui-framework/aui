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
#include <csignal>
#include <cstdio>

#include <AUI/IO/APath.h>

// The POSIX signal handler (AFatalException.cpp) must terminate the process via std::_Exit: destructors of static
// objects run inside the signal handler on an already broken process state and cause secondary crashes.
#if !AUI_PLATFORM_WIN && defined(AUI_CATCH_UNHANDLED) && AUI_ENABLE_DEATH_TESTS

extern void aui_init_signal_handler();

namespace {
// If this destructor ever runs, the marker file appears on disk. The signal handler must terminate the process
// before any static destructor gets a chance to execute.
struct StaticDestructorProbe {
    APath markerFile;

    ~StaticDestructorProbe() {
        FILE* f = std::fopen(markerFile.toStdString().c_str(), "w");
        if (f != nullptr) {
            std::fputs("the static destructor of StaticDestructorProbe did run", f);
            std::fclose(f);
        }
    }
};

APath markerPath() {
    return APath::getDefaultPath(APath::TEMP) / "aui.AFatalExceptionTest.static_destructor_marker";
}
}// namespace

TEST(AFatalException, SignalHandlerExitsWithoutStaticDestructorsOnAbort) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    auto path = markerPath();
    if (path.exists()) {
        path.removeFile();
    }

    EXPECT_EXIT(
            {
                static StaticDestructorProbe probe { markerPath() };   // constructed in the child process only
                aui_init_signal_handler();
                std::raise(SIGABRT);
            },
            testing::ExitedWithCode(255),   // -1 passed to std::_Exit
            "");

    EXPECT_FALSE(path.exists());
}

TEST(AFatalException, SignalHandlerExitsWithoutStaticDestructorsOnSegfault) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    auto path = markerPath();
    if (path.exists()) {
        path.removeFile();
    }

    EXPECT_EXIT(
            {
                static StaticDestructorProbe probe { markerPath() };   // constructed in the child process only
                aui_init_signal_handler();
                *static_cast<volatile int*>(nullptr) = 0;
            },
            testing::ExitedWithCode(255),   // -1 passed to std::_Exit
            "");

    EXPECT_FALSE(path.exists());
}

#endif
