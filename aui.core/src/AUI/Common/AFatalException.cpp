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
// Created by alex2772 on 1/14/22.
//

#include <AUI/Platform/AProgramModule.h>
#include "AFatalException.h"
#include "AUI/Thread/AThread.h"
#include "AUI/Traits/memory.h"
#include "AUI/Logging/ALogger.h"

AFatalException::Handler& AFatalException::handler() {
    static Handler h;
    return h;
}

AString AFatalException::getMessage() const noexcept {
    return "{} at address {}"_format(mSignalName, mAddress);
}

#ifdef AUI_CATCH_UNHANDLED

extern "C" {
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
}

#if !AUI_PLATFORM_WIN

extern "C" {
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#if !AUI_PLATFORM_ANDROID && !AUI_PLATFORM_EMSCRIPTEN
#include <execinfo.h>
#endif
#include <dlfcn.h>
}

#include <iterator>
#include <cstdlib>
#include <cxxabi.h>
void restoreRt() {
    printf("restoreRt");
}
static void unblockSignal(int signum __attribute__((__unused__)))
{
    sigset_t sigs;
    sigemptyset(&sigs);
    sigaddset(&sigs, signum);
    sigprocmask(SIG_UNBLOCK, &sigs, NULL);
}

namespace aui::impl::AThread {
    void executeForcedPayload();
}

// The signals onSignal terminates the process on.
static constexpr int fatalSignals[] = { SIGILL, SIGFPE, SIGSEGV, SIGABRT };

// Dispositions that were installed before AUI took over the fatal signals. Crash reporters (Firebase Crashlytics,
// Sentry) install their handlers before the application initializes AUI, and the signals must reach them, so
// aui_init_signal_handler saves the replaced dispositions here, indexed as in fatalSignals. A zeroed entry (i.e.
// SIG_DFL) means "no previous handler".
static struct sigaction previousDispositions[std::size(fatalSignals)];

// The disposition that preceded AUI's own one for the given signal; nullptr if onSignal does not terminate on it.
// Static storage that is only written by aui_init_signal_handler - no synchronization needed.
static struct sigaction* previousDisposition(int signal) {
    for (std::size_t i = 0; i < std::size(fatalSignals); ++i) {
        if (fatalSignals[i] == signal) {
            return &previousDispositions[i];
        }
    }
    return nullptr;
}

// Passes the signal to the handler that was installed before AUI's own one, if any. If the previous handler returns,
// the caller terminates the process. Async-signal-safe: reads of static storage and a call into the previous handler
// only.
static void passSignalToPreviousHandler(int c, siginfo_t * info, void *context) {
    // sa_handler and sa_sigaction share storage, so SIG_DFL and SIG_IGN are recognized through sa_handler whatever
    // flags the disposition was installed with.
    const struct sigaction* previous = previousDisposition(c);
    if (previous == nullptr || previous->sa_handler == SIG_DFL || previous->sa_handler == SIG_IGN) {
        return;
    }
    if (previous->sa_flags & SA_SIGINFO) {
        previous->sa_sigaction(c, info, context);
    } else {
        previous->sa_handler(c);
    }
}

static void onSignal(int c, siginfo_t * info, void *_p) {
    if (c == SIGUSR1) {
        // custom payload execution (AThread::threadStacktrace())
        aui::impl::AThread::executeForcedPayload();
        unblockSignal(SIGUSR1);
        return;
    }
    const char* signalName = strsignal(c);
    if (!signalName) signalName = "unknown signal";
    AFatalException e(signalName, c);

    aui::logger().err("SignalHandler")
        << "Caught signal: " << signalName << "(" << c << ")\n" << AStacktrace::capture(3);

    switch (c) {
        default:
            break;
        case SIGILL:
        case SIGFPE:
        case SIGSEGV:
        case SIGABRT:
            unblockSignal(c);
            // The previous handler (typically a crash reporter) is invoked after unblocking the signal so that it
            // operates on the same conditions as if it were the only handler.
            passSignalToPreviousHandler(c, info, _p);
            // The process state here is already broken. Unlike _Exit, std::exit runs atexit handlers and destructors
            // of static objects inside the signal handler, causing secondary crashes that hide the original signal
            // (observed on iOS: abort() -> onSignal -> std::exit -> static ~Lua -> lua_close -> SIGSEGV).
            // std::_Exit is async-signal-safe and leaves static objects alone. No explicit flushing is needed: ALogger
            // flushes both stdout and its log file on every entry (sinks receive their entries synchronously as well).
            // Note that ALogger and AStacktrace::capture are not strictly async-signal-safe themselves - a deliberate
            // tradeoff in favor of logging the crash reason.
            std::_Exit(-1);
    }
}

#else

static void __cdecl onSignal(int c) {
    const char* signalName = "unknown signal";

    switch (c) {
        case SIGILL:
            signalName = "Illegal instruction";
            break;
        case SIGFPE:
            signalName = "floating point exception";
            break;
        case SIGSEGV:
            signalName = "access violation";
            break;
        case SIGABRT:
            signalName = "abort";
            break;
    }
    AFatalException e(signalName, c);

    aui::logger().err("SignalHandler")
        << "Caught signal: " << signalName << "(" << c << ")\n" << AStacktrace::capture(3);

    //throw e;
}
#endif

void aui_init_signal_handler() {
#if !AUI_PLATFORM_WIN
    struct sigaction act;
    aui::zero(act);
    act.sa_sigaction = onSignal;
    sigemptyset (&act.sa_mask);
    act.sa_flags = SA_SIGINFO|0x4000000;
#ifdef __linux
    act.sa_restorer = restoreRt;
#endif
    //auto r = syscall(SYS_rt_sigaction, SIGSEGV, &act, nullptr, _NSIG / 8);
    //assert(r == 0);
    // Save the dispositions we are replacing: the fatal signals must reach the handlers installed before AUI
    // (typically crash reporters). A re-initialization must not chain into AUI's own handler (a self-loop), so
    // the disposition saved on the earlier initialization is kept in that case.
    for (std::size_t i = 0; i < std::size(fatalSignals); ++i) { // SIGABRT is also for assertions
        struct sigaction previous;
        sigaction(fatalSignals[i], &act, &previous);
        if ((previous.sa_flags & SA_SIGINFO) == 0 || previous.sa_sigaction != onSignal) {
            previousDispositions[i] = previous;
        }
    }
    sigaction(SIGUSR1, &act, nullptr); // custom payloads, such as AThread::threadStacktrace
#else

    signal(SIGILL, onSignal);
    signal(SIGFPE, onSignal);
    signal(SIGSEGV, onSignal);
    signal(SIGABRT, onSignal); // for assertions
#endif
}

#endif


static AStacktrace makeFatalExceptionStacktrace() {
    auto r = AStacktrace::capture(1);
    if (r.entries().empty()) {
        return r;
    }
#ifdef AUI_CATCH_UNHANDLED
#if AUI_PLATFORM_WIN
    return r.stripBeforeFunctionCall(reinterpret_cast<void*>(AProgramModule::load("ntdll")->getProcAddressRawPtr("KiUserExceptionDispatcher")), 0x100);
#else
    auto range = r.stripBeforeFunctionCall(reinterpret_cast<void*>(onSignal), 0x100);
#if AUI_PLATFORM_ANDROID
    return decltype(range)(range.begin() + 2, range.end());
#elif AUI_PLATFORM_APPLE
    return range;
#else
    return decltype(range)(range.begin() + 1, range.end());
#endif
#endif
#else
    return r;
#endif
}

AFatalException::AFatalException(std::string_view signalName, int nativeSignalId) :
        AException(makeFatalExceptionStacktrace()),
        mSignalName(signalName), mNativeSignalId(nativeSignalId) // avoiding unrecommended operations as much as possible
{
    mAddress = [&]() -> void* {
        const auto& e = stacktrace().entries();
        if (e.empty()) {
            return nullptr;
        }
        return e.first().ptr();
    }();

    if (handler())
        handler()(this);
}
