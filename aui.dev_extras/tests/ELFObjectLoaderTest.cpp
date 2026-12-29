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

#include "ELFObjectLoaderTest_target.h"

int elf_loader_target::answer() { return 40; }

// the object file of version 2 of ELFObjectLoaderTest_target.cpp (aui.dev_extras/CMakeLists.txt): Linux, x86_64
#ifdef AUI_ELF_LOADER_PATCH_OBJECT

#include <gtest/gtest.h>
#include <thread>
#include "AUI/Platform/AProcess.h"
#include "AUI/Platform/linux/ELFObjectLoader.h"

using namespace elf_loader_target;

// a namesake of the one in ELFObjectLoaderTest_target.cpp: the patch must not hook this one
static int namesake() { return 7; }

namespace {

/**
 * @brief The tests' own executable patched with version 2 of ELFObjectLoaderTest_target.cpp, once for all the tests.
 */
class ELFObjectLoaderTest : public testing::Test {
protected:
    // its pages are where the hooked functions jump to: declared first, it is destroyed after everything below
    static inline AOptional<ELFObjectLoader> loader;
    static inline bool loaded = false;

    // the state of version 1 before the patch
    static inline AOptional<Steps> suspended;
    static inline int firstStep = 0;
    static inline int callsBefore = 0;
    static inline int counterBefore = 0;

    // ran spin() while the patch hooked it
    static inline bool spinnerWentOn = false;

    static void SetUpTestSuite() {
        suspended.emplace(steps());
        firstStep = suspended->next();
        callsBefore = countCall();
        counterBefore = bumpCounter();

        std::thread spinner([] {
            spin();
            spinnerWentOn = true;
        });
        while (!spinning()) {
            std::this_thread::yield();
        }

        loader.emplace(AProcess::self()->getPathToExecutable());
        loaded = loader->load(AUI_ELF_LOADER_PATCH_OBJECT);

        stopSpinning();
        spinner.join();
    }
};

}   // namespace

TEST_F(ELFObjectLoaderTest, Links) { EXPECT_TRUE(loaded); }

// an audio thread mixing while the game patched a scene got SIGSEGV: the page of a hooked function was not executable
TEST_F(ELFObjectLoaderTest, AThreadRunningAHookedFunctionGoesOn) { EXPECT_TRUE(spinnerWentOn); }

TEST_F(ELFObjectLoaderTest, FunctionsRunTheNewCode) { EXPECT_EQ(version(), 2); }

TEST_F(ELFObjectLoaderTest, LocalSymbolsAreTheOnesOfTheirTranslationUnit) {
    // `static int namesake()` is in both units: the patch replaces the one of its own unit
    EXPECT_EQ(namesake100(), 200);
    EXPECT_EQ(namesake(), 7);
}

TEST_F(ELFObjectLoaderTest, GlobalVariablesKeepTheirState) {
    EXPECT_EQ(callsBefore, 1);
    EXPECT_EQ(countCall(), 11);
}

TEST_F(ELFObjectLoaderTest, ThreadLocalsAreTheOnesOfTheExecutable) {
    EXPECT_EQ(counterBefore, 1);
    EXPECT_EQ(bumpCounter(), 101);
    int otherThread = 0;
    std::thread([&] { otherThread = bumpCounter(); }).join();
    EXPECT_EQ(otherThread, 100);   // a thread of its own: its own counter
}

TEST_F(ELFObjectLoaderTest, AddressOfAFunctionOfAnotherUnit) {
    // position independent code takes it from the GOT (R_X86_64_REX_GOTPCRELX)
    EXPECT_EQ(answerPlusVersion(), 42);
}

TEST_F(ELFObjectLoaderTest, SuspendedCoroutineFinishesWithTheOldCode) {
    // its frame has the layout and the suspend points of version 1
    EXPECT_EQ(firstStep, 10);
    EXPECT_EQ(suspended->next(), 11);
    EXPECT_EQ(suspended->next(), -1);
}

TEST_F(ELFObjectLoaderTest, NewCoroutineRunsTheNewCode) {
    auto s = steps();
    EXPECT_EQ(s.next(), 20);
    EXPECT_EQ(s.next(), 21);
    EXPECT_EQ(s.next(), 22);
    EXPECT_EQ(s.next(), -1);
}

TEST(ELFObjectLoader, CoroutineContinuations) {
    // GCC
    EXPECT_TRUE(ELFObjectLoader::isCoroutineContinuation("_ZN17elf_loader_target5stepsEv.actor"));
    EXPECT_TRUE(ELFObjectLoader::isCoroutineContinuation("_ZN17elf_loader_target5stepsEv.destroy"));
    // Clang
    EXPECT_TRUE(ELFObjectLoader::isCoroutineContinuation("_ZN17elf_loader_target5stepsEv.resume"));
    EXPECT_TRUE(ELFObjectLoader::isCoroutineContinuation("_ZN17elf_loader_target5stepsEv.cleanup"));
    // the ramp
    EXPECT_FALSE(ELFObjectLoader::isCoroutineContinuation("_ZN17elf_loader_target5stepsEv"));
}

#endif
