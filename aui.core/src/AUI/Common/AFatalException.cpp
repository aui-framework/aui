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

static void onSignal(int c, siginfo_t * info, void *_p __attribute__ ((__unused__))) {
    if (c == SIGUSR1) {
        // custom payload execution (AThread::threadStacktrace())
        aui::impl::AThread::executeForcedPayload();
        unblockSignal(SIGUSR1);
        return;
    }
    const char* signalName = strsignal(c);
    if (!signalName) signalName = "unknown signal";
    AFatalException e(signalName, c);

    ALogger::err("SignalHandler") << "Caught signal: " << signalName << "(" << c << ")\n" << AStacktrace::capture(3);

    switch (c) {
        default:
            break;
        case SIGILL:
        case SIGFPE:
        case SIGSEGV:
        case SIGABRT:
            unblockSignal(c);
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

    ALogger::err("SignalHandler") << "Caught signal: " << signalName << "(" << c << ")\n" << AStacktrace::capture(3);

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
    sigaction(SIGILL, &act, nullptr);
    sigaction(SIGFPE, &act, nullptr);
    sigaction(SIGSEGV, &act, nullptr);
    sigaction(SIGABRT, &act, nullptr); // for assertions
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
