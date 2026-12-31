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

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <AUI/Traits/strings.h>   // "..."_format
#include <string_view>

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

APath markerPath(std::string_view suffix = "static_destructor_marker") {
    return APath::getDefaultPath(APath::TEMP) / "aui.AFatalExceptionTest.{}"_format(suffix);
}

// Writes one byte to the marker file using async-signal-safe syscalls only (open/write/close), so that it can be
// called from within a signal handler.
void writeMarkerByte(const APath& markerFile, char value, int extraFlags = 0) {
    int fd = ::open(markerFile.toStdString().c_str(), O_CREAT | O_WRONLY | extraFlags, 0644);
    if (fd == -1) {
        return;
    }
    const ssize_t written = ::write(fd, &value, sizeof(value));
    (void) written;
    ::close(fd);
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

// AUI must not discard the disposition it replaces: crash reporters (Firebase Crashlytics, Sentry) install their
// handlers before the application initializes AUI, and the signal has to reach them.
TEST(AFatalException, SignalHandlerPassesSignalToPreviousHandler) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    auto path = markerPath("previous_handler");
    if (path.exists()) {
        path.removeFile();
    }

    EXPECT_EXIT(
            {
                // A plain signal()-style handler (without SA_SIGINFO). Async-signal-safe syscalls only.
                static const APath markerFile = markerPath("previous_handler");
                std::signal(SIGABRT, [](int) {
                    writeMarkerByte(markerFile, 'x');
                });
                aui_init_signal_handler();
                std::raise(SIGABRT);
            },
            testing::ExitedWithCode(255),   // -1 passed to std::_Exit after the previous handler returned
            "");

    EXPECT_TRUE(path.exists());
}

TEST(AFatalException, SignalHandlerPassesSiginfoToPreviousSigactionHandler) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    auto path = markerPath("siginfo");
    if (path.exists()) {
        path.removeFile();
    }

    EXPECT_EXIT(
            {
                // A sigaction + SA_SIGINFO handler: the siginfo and the context of the raise() call must be
                // forwarded to it.
                static const APath markerFile = markerPath("siginfo");
                struct sigaction act {};
                act.sa_sigaction = [](int sig, siginfo_t* info, void* context) {
                    if (info == nullptr || context == nullptr || info->si_signo != sig) {
                        return;
                    }
                    writeMarkerByte(markerFile, 'x');
                };
                act.sa_flags = SA_SIGINFO;
                sigemptyset(&act.sa_mask);
                sigaction(SIGABRT, &act, nullptr);
                aui_init_signal_handler();
                std::raise(SIGABRT);
            },
            testing::ExitedWithCode(255),   // -1 passed to std::_Exit after the previous handler returned
            "");

    EXPECT_TRUE(path.exists());
}

// Calling aui_init_signal_handler twice must not save AUI's own handler as the previous disposition: a raised
// signal would chain back into AUI's handler (a self-loop) instead of reaching the handler installed before AUI.
TEST(AFatalException, SignalHandlerReinitKeepsSingleChain) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    auto path = markerPath("reinit");
    if (path.exists()) {
        path.removeFile();
    }

    EXPECT_EXIT(
            {
                // Appends one byte per invocation: the file size tells how many times the previous handler ran.
                static const APath markerFile = markerPath("reinit");
                std::signal(SIGABRT, [](int) {
                    writeMarkerByte(markerFile, 'x', O_APPEND);
                });
                aui_init_signal_handler();
                aui_init_signal_handler();
                std::raise(SIGABRT);
            },
            testing::ExitedWithCode(255),   // -1 passed to std::_Exit after the previous handler returned
            "");

    ASSERT_TRUE(path.exists());
    EXPECT_EQ(path.fileSize(), 1u);
}

#endif
