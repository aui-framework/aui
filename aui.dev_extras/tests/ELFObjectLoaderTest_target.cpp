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

// Built into the tests as version 1, and with AUI_ELF_LOADER_PATCH as the object file of version 2 that
// ELFObjectLoaderTest.cpp links into the running tests.

#include "ELFObjectLoaderTest_target.h"

namespace {
#ifdef AUI_ELF_LOADER_PATCH
constexpr int VERSION = 2;
#else
constexpr int VERSION = 1;
#endif
}   // namespace

namespace elf_loader_target {

int calls = 0;
thread_local int counter = 0;
bool inLoop = false;
bool stop = false;

}   // namespace elf_loader_target

// a namesake of ELFObjectLoaderTest.cpp's: a local symbol of the same name in another translation unit
static int namesake() { return VERSION * 100; }

int elf_loader_target::version() { return VERSION; }

int elf_loader_target::namesake100() { return namesake(); }

int elf_loader_target::countCall() { return calls += VERSION == 1 ? 1 : 10; }

int elf_loader_target::bumpCounter() { return counter += VERSION == 1 ? 1 : 100; }

int elf_loader_target::answerPlusVersion() {
    int (*volatile function)() = &answer;   // volatile: the address is taken, not a direct call
    return function() + VERSION;
}

// the GCC builtins, not std::atomic: its member functions would be hooked as well, under the running thread's feet.
// The patch is built for Linux only (aui.dev_extras/CMakeLists.txt), MSVC compiles version 1 without these.
#ifdef __GNUC__
void elf_loader_target::spin() {
    __atomic_store_n(&inLoop, true, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
    }
}

bool elf_loader_target::spinning() { return __atomic_load_n(&inLoop, __ATOMIC_ACQUIRE); }

void elf_loader_target::stopSpinning() { __atomic_store_n(&stop, true, __ATOMIC_RELEASE); }
#endif

elf_loader_target::Steps elf_loader_target::steps() {
#ifdef AUI_ELF_LOADER_PATCH
    co_yield 20;
    co_yield 21;
    co_yield 22;
#else
    co_yield 10;
    co_yield 11;
#endif
}
