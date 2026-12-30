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

#include <gmock/gmock.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>

using namespace aui;
using namespace ass;

/**
 * This test suite checks a simple program.
 * There's a button "Say hello":
 * ___________-[]X_
 * |              |
 * |  [Say hello] |
 * |              |
 * |______________|
 *
 *
 * when it's pressed, a message appears:
 * ___________-[]X_
 * |              |
 * |  [Say hello] |
 * |    Hello!    |
 * |______________|
 *
 * that's it.
 */

// [click_fixture]
class UIClick : public testing::UITest {
public:

protected:
    class TestWindow : public AWindow {
    private:
        _<ALabel> mHelloLabel;

    public:
        TestWindow() {
            setContents(
                Centered {} += {
                  Vertical {} += {
                    (aui::Button { .isDefault = true } += { aui::Label { .text = "Say hello" }, })
                            .connect(&AView::clicked, this,
                                     [&] {
                                         mHelloLabel->setVisibility(Visibility::VISIBLE);
                                         onButtonClicked();
                                     })
                            .connect(
                                &AView::clickedRightOrLongPressed, this, [&] { onButtonClickedRightOrLongPressed(); })
                            .connect(&AView::doubleClicked, this, [&] { onButtonDoubleClicked(); }),
                    mHelloLabel = _new<ALabel>("Hello!") AUI_LET { it->setVisibility(Visibility::INVISIBLE); },
                  },
                });

            pack();
        }

        MOCK_METHOD(void, onButtonClicked, (), ());
        MOCK_METHOD(void, onButtonDoubleClicked, (), ());
        MOCK_METHOD(void, onButtonClickedRightOrLongPressed, (), ());
    };

    void SetUp() override {
        UITest::SetUp();

        mTestWindow = _new<TestWindow>();
        mTestWindow->show();
    }

    void TearDown() override {
        mTestWindow = nullptr;
        UITest::TearDown();
    }

    _<TestWindow> mTestWindow;
};
// [click_fixture]

/**
 * Checks that the message is not appeared yet.
 */
TEST_F(UIClick, HelloIsNotAppeared) {
    // check label is not visible
    By::text("Hello!").check(notVisible(), "label is visible");
}

/**
 * Checks that the message appears when button is clicked.
 */
// [click_test]
TEST_F(UIClick, HelloAppearsAfterClick) {
    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(1);
    // press the button
    By::text("Say hello").perform(click());

    // check label is appeared
    By::text("Hello!").check(visible(), "label is not appeared");
}
// [click_test]

/**
 * Checks clickedRightOrLongPressed by right clicking.
 */
// [right_click]
TEST_F(UIClick, RightClick) {
    // check clicked right or long pressed signal emitted
    EXPECT_CALL(*mTestWindow, onButtonClickedRightOrLongPressed).Times(1);

    // press the button
    By::text("Say hello").perform(clickRight());
}
// [right_click]

/**
 * Checks clickedRightOrLongPressed by right clicking.
 */
// [long_press]
TEST_F(UIClick, LongPress) {
    // check clicked right or long pressed signal is emitted
    EXPECT_CALL(*mTestWindow, onButtonClickedRightOrLongPressed).Times(1);

    // press the button
    By::text("Say hello").perform(gestureLongPress());
}
// [long_press]

/**
 * Checks if clicks will be performed after onPointerPressed and onPointerReleased
 */
TEST_F(UIClick, Click) {
    // check clicked singal is emitted
    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(1);

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });
}

/**
 * Checks if double click signal will be emitted after two onPointerPressed and onPointerReleased
 */
TEST_F(UIClick, DoubleClickEmit) {
    testing::InSequence s;

    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(2);
    EXPECT_CALL(*mTestWindow, onButtonDoubleClicked).Times(1);

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });
}

/**
 * Checks if double click signal will not be emitted after two onPointerPressed and onPointerReleased with delay
 */
TEST_F(UIClick, DoubleClickNoEmit) {
    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(2);
    EXPECT_CALL(*mTestWindow, onButtonDoubleClicked).Times(0);

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    AThread::sleep(ASurface::DOUBLECLICK_MAX_DURATION * 2);

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });
}

TEST_F(UIClick, Click2) {
    // check clicked singal is emitted
    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(1);
    mTestWindow->setContents(
        Centered {} += {
          Vertical {} += {
            (aui::Button {} += { aui::Label { .text = "Say hello" }, })
                .connect(&AView::clicked, mTestWindow, [this] { mTestWindow->onButtonClicked(); }),
          },
        });

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });
}

TEST_F(UIClick, Click3) {
    // check clicked singal is emitted
    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(1);
    mTestWindow->setContents(
        Centered {} += {
          Vertical {} += {
            Button { .onClick = [this] { mTestWindow->onButtonClicked(); } } += {
              Label { .text = "Say hello" },
            },
          },
        });

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });
}

TEST_F(UIClick, NoClick) {
    EXPECT_CALL(*mTestWindow, onButtonClicked).Times(0);
    mTestWindow->setContents(
        Centered {} += {
          Vertical {} += {
            Button {} += {
              Label { .text = "Say hello" },
            },
          },
        });

    mTestWindow->onPointerPressed(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });

    mTestWindow->onPointerReleased(
        { .position = By::text("Say hello").one()->getCenterPointInWindow(), .asButton = AInput::LBUTTON });
}
