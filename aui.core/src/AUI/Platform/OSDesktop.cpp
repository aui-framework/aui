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

#include <chrono>
#if !(AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS)
#include <AUI/api.h>
#include <AUI/Common/AStringVector.h>
#include <AUI/Thread/IEventLoop.h>
#include <AUI/Common/AException.h>
#include "AUI/Logging/ALogger.h"
#include "AUI/Util/Util.h"
#include "AUI/Util/kAUI.h"
#include <AUI/Util/ACleanup.h>
#include <AUI/Common/ATimer.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AApplication.h>

#if AUI_PLATFORM_WIN
#include <memory>
#include <windows.h>
#include <shellapi.h>
#endif

using namespace std::chrono_literals;
static constexpr auto MAX_PROCESSING_ITERATIONS_PER_FRAME = 100'000;
static constexpr auto MAX_PROCESSING_TIME_FOR_ALL_TASKS = 10ms;
static constexpr auto MAX_PROCESSING_TIME_FOR_ONE_TASK = 1ms;

static const ALogCategory LOG_TASK { "aui.ui.task" };
static const ALogCategory LOG_QUEUE { "aui.ui.queue" };

class UIThread: public AAbstractThread {
    static void runTask(const AMessageQueue<>::Message& task) {
        if (!LOG_TASK.isEnabled(ALogger::WARN)) {
            task();
            return;
        }

        const auto time = util::measureExecutionTime<std::chrono::microseconds>(task);
        if (time >= MAX_PROCESSING_TIME_FOR_ONE_TASK) {
            aui::logger().warn(
                LOG_TASK, "Execution of a task took {}us to execute which may cause UI lag.", time.count());
        }
    }

public:
    UIThread() noexcept: AAbstractThread(std::this_thread::get_id()) {}

protected:
    void processMessagesImpl() override {
        AUI_ASSERTX(mId == std::this_thread::get_id(),
                    "AAbstractThread::processMessages() should not be called from other thread");
        std::unique_lock lock(mMessageQueue.sync(), std::defer_lock);

        using namespace std::chrono;

        auto beginTime = system_clock::now();
        for (std::size_t i = 0; i <= MAX_PROCESSING_ITERATIONS_PER_FRAME && !mMessageQueue.messages().empty() && lock.try_lock(); ++i)
        {
            auto f = std::move(mMessageQueue.messages().front());
            mMessageQueue.messages().pop_front();
            lock.unlock();
            runTask(f);

            if (i % 10'000 == 0) {
                if (system_clock::now() - beginTime >= MAX_PROCESSING_TIME_FOR_ALL_TASKS) {
                    break;
                }
            }
        }
        lock.lock();
        {
            static std::size_t prevRecord = 1;
            const auto currentSize = mMessageQueue.messages().size();
            lock.unlock();
            if (const auto r = currentSize / 10'000; r > prevRecord && LOG_QUEUE.isEnabled(ALogger::WARN)) {
                prevRecord = r;
                aui::logger().warn(LOG_QUEUE) << currentSize << " tasks for UI thread?";
            }
            if (currentSize > 1'000'000) {
                // throw AException("{} tasks on UI thread - assuming application has frozen"_format(currentSize));
            }
        }
    }
};

void setupUIThread() noexcept {
    AAbstractThread::threadStorage() = _new<UIThread>();
}

void afterEntryCleanup() {
    ACleanup::inst().afterEntryPerform();
}

static ACommandLineArgs& argsImpl() {
    static ACommandLineArgs args;
    return args;
}

const ACommandLineArgs& aui::args() noexcept {
    return argsImpl();
}

namespace aui::detail {
    int argc;
    char** argv;
}

AUI_EXPORT int aui_main(int argc, char** argv, int(*aui_entry)(const AStringVector&)) {
    aui::detail::argc = argc;
    aui::detail::argv = argv;
    setupUIThread();
    ATimer::scheduler();
    {
        [[maybe_unused]] auto mainThread = AThread::main();
    }

    AThread::setName("UI thread");

#if AUI_PLATFORM_WIN
    if (argc == 0) {
        // WinMain: split the command line by the rules of the CRT (quotes, \" escapes, runs of whitespace)
        int count = 0;
        std::unique_ptr<LPWSTR, decltype(&LocalFree)> argvW(CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
        for (int i = 0; argvW && i < count; ++i) {
            argsImpl() << AString(reinterpret_cast<const char16_t*>(argvW.get()[i]));
        }
    }
#endif
    for (int i = 0; i < argc; ++i) {
        argsImpl() << argv[i];
    }
    int r = -1;

#ifdef AUI_CATCH_UNHANDLED
    extern void aui_init_signal_handler();
    aui_init_signal_handler();
#endif
    try {
        r = aui_entry(argsImpl());
        r = aui::detail::application::runMainLoopIfHeld(r);
    } catch (const AException& e) {
        aui::logger().err("AUI") << "Uncaught exception: " << e;
    } catch (const std::exception& e) {
        aui::logger().err("AUI") << "Uncaught std exception: " << e.what();
    } catch (...) {
        aui::logger().err("AUI") << "Uncaught unknown exception";
    }
    afterEntryCleanup();
    return r;
}
#endif
