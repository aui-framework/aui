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

#include <AUI/api.h>

#if AUI_PLATFORM_WIN
#include <gtest/gtest.h>
#include <AUI/UITest.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/View/ATextField.h>

namespace {

/**
 * Feeds WM_CHAR straight into the window procedure, the way the system delivers typed and IME-committed text.
 */
class RecordingWindow : public AWindow {
public:
    RecordingWindow() : AWindow("recording", 100_px, 100_px) {}

    void onCharEntered(AChar c) override { chars.push_back(c.codepoint()); }

    void wmChar(char16_t unit) { winProc(mHandle, WM_CHAR, unit, 0); }

    std::u32string chars;
};

}   // namespace

class WmCharTest : public testing::UITest {
protected:
    void SetUp() override {
        UITest::SetUp();
        mWindow = _new<RecordingWindow>();
    }

    _<RecordingWindow> mWindow;
};

TEST_F(WmCharTest, BmpCharactersPassThrough) {
    mWindow->wmChar(u'a');
    mWindow->wmChar(u'\uC548');   // 안, a Korean IME commit
    EXPECT_EQ(mWindow->chars, U"a\uC548");
}

TEST_F(WmCharTest, SurrogatePairIsOneCharacter) {
    // U+1F60A arrives from the emoji panel as D83D DE0A.
    mWindow->wmChar(0xD83D);
    EXPECT_TRUE(mWindow->chars.empty());
    mWindow->wmChar(0xDE0A);
    mWindow->wmChar(u'b');
    EXPECT_EQ(mWindow->chars, U"\U0001F60Ab");
}

TEST_F(WmCharTest, SurrogatePairCannotSpanTwoEditors) {
    const auto first = _new<ATextField>();
    const auto second = _new<ATextField>();
    mWindow->setFocusedView(first);
    mWindow->wmChar(0xD83D);
    mWindow->setFocusedView(second);
    mWindow->wmChar(0xDE0A);
    EXPECT_TRUE(mWindow->chars.empty());
}

TEST_F(WmCharTest, WindowFocusLossDiscardsPendingSurrogate) {
    mWindow->wmChar(0xD83D);
    mWindow->onFocusLost();
    mWindow->onFocusAcquired();
    mWindow->wmChar(0xDE0A);
    EXPECT_TRUE(mWindow->chars.empty());
}

TEST_F(WmCharTest, UnpairedSurrogatesAreDropped) {
    mWindow->wmChar(0xDE0A);   // low without high
    mWindow->wmChar(0xD83D);   // high followed by a non-surrogate
    mWindow->wmChar(u'c');
    mWindow->wmChar(0xD83D);   // high replaced by another high
    mWindow->wmChar(0xD83D);
    mWindow->wmChar(0xDE00);
    EXPECT_EQ(mWindow->chars, U"c\U0001F600");
}
#endif
