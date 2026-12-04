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
#include <clocale>
#include <cstring>
#if !AUI_PLATFORM_WIN
#include <langinfo.h>
#endif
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
#include <AUI/Logging/ALogger.h>

#endif


using namespace std::chrono_literals;
static constexpr auto MAX_PROCESSING_ITERATIONS_PER_FRAME = 100'000;
static constexpr auto MAX_PROCESSING_TIME_FOR_ALL_TASKS = 10ms;
static constexpr auto MAX_PROCESSING_TIME_FOR_ONE_TASK = 1ms;

class UIThread: public AAbstractThread {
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
            auto time = util::measureExecutionTime<microseconds>(f);
            // TODO dynamically enable/disable logging
            /*
            ALOG_DEBUG("Performance")
                    << "Executing:\n"
                    << f.stacktrace
                    << " - ...\n";
            */

            if (time >= MAX_PROCESSING_TIME_FOR_ONE_TASK) {
                ALogger::warn("Performance")
                    << "Execution of a task took " << time.count() << "us to execute which may cause UI lag.\n"
                    << " - ...\n";
            }

            if (i % 10000 == 0) {
                if (system_clock::now() - beginTime >= MAX_PROCESSING_TIME_FOR_ALL_TASKS) {
                    break;
                }
            }
        }
        lock.lock();
        {
            static std::size_t prevRecord = 1;
            auto currentSize = mMessageQueue.messages().size();
            if (auto r = currentSize / 10000; r > prevRecord) {
                prevRecord = r;
                ALogger::warn("Performance") << currentSize << " tasks for UI thread?";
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

    void initUtf8Locale() noexcept {
        // XIM and multibyte preedit decoding use the process locale. Start with the user's environment, then
        // require a UTF-8 locale so CJK composition is not decoded using the default ASCII-only "C" locale.
        const char* loc = std::setlocale(LC_ALL, "");
        bool isUtf8 = false;
#if !AUI_PLATFORM_WIN
        if (loc != nullptr) {
            const char* codeset = nl_langinfo(CODESET);
            if (codeset != nullptr && (std::strcmp(codeset, "UTF-8") == 0 || std::strcmp(codeset, "utf8") == 0 || std::strcmp(codeset, "UTF8") == 0)) {
                isUtf8 = true;
            }
        }
#endif
        if (!isUtf8) {
#if AUI_PLATFORM_WIN
            if (std::setlocale(LC_ALL, ".UTF-8") == nullptr && std::setlocale(LC_ALL, ".UTF8") == nullptr) {
                ALogger::warn("AUI") << "Failed to select a UTF-8 locale; falling back to C";
                std::setlocale(LC_ALL, "C");
            }
#else
            if (std::setlocale(LC_ALL, "C.UTF-8") == nullptr && std::setlocale(LC_ALL, "en_US.UTF-8") == nullptr && std::setlocale(LC_ALL, "UTF-8") == nullptr) {
                ALogger::warn("AUI") << "Failed to select a UTF-8 locale; falling back to C";
                std::setlocale(LC_ALL, "C");
            }
#endif
        }
        // Keep numeric parsing and formatting independent of the user's decimal separator.
        std::setlocale(LC_NUMERIC, "C");
    }
}

AUI_EXPORT int aui_main(int argc, char** argv, int(*aui_entry)(const AStringVector&)) {
    aui::detail::initUtf8Locale();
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
        ALogger::err("AUI") << "Uncaught exception: " << e;
    } catch (const std::exception& e) {
        ALogger::err("AUI") << "Uncaught std exception: " << e.what();
    } catch (...) {
        ALogger::err("AUI") << "Uncaught unknown exception";
    }
    afterEntryCleanup();
    return r;
}
#endif
