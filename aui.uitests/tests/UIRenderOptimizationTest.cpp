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

#include "AUI/ASS/Property/FixedSize.h"
#include "AUI/ASS/Property/TransformOffset.h"
#include "AUI/Event/AScrollEvent.h"
#include "AUI/UITest.h"
#include "AUI/Render/ARenderContext.h"
#include "AUI/View/AScrollAreaViewport.h"
#include "glm/fwd.hpp"
#include <gmock/gmock-cardinalities.h>
#include <gmock/gmock.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>
#include <AUI/View/AScrollArea.h>
#include <gtest/gtest.h>

using namespace declarative;

/**
 * This test suite checks that views that 100% should not be rendered (i.e. outside of scroll area bounding box) are
 * not actually rendered.
 */

namespace {
class ViewMock: public AView {
public:
    MOCK_METHOD(void, render, (ARenderContext), ());
};
}


class UIRenderOptimizationTest: public testing::UITest {
    public:
    protected:

        class TestWindow: public AWindow {
        public:
            _<ViewMock> mTop;
            _<ViewMock> mCenter;
            _<ViewMock> mBottom;
            _<AScrollArea> mScroll;
            TestWindow() {
                setContents(Centered {
                    mScroll = AScrollArea::Builder().withContents(Vertical {
                        mTop = _new<ViewMock>() AUI_OVERRIDE_STYLE { ass::FixedSize { 10_px } },
                        // big enough to push away bottom view
                        mCenter = _new<ViewMock>() AUI_OVERRIDE_STYLE { ass::FixedSize { 1000_px } },
                        mBottom = _new<ViewMock>() AUI_OVERRIDE_STYLE { ass::FixedSize { 10_px } },
                    }).build() AUI_OVERRIDE_STYLE { ass::FixedSize(200_px) },
                });

                pack();
            }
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

/**
 * Checks that in beginning of the scrollarea, bottom view is not rendered.
 */
TEST_F(UIRenderOptimizationTest, BeginningOfScrollArea) {
    EXPECT_CALL(*mTestWindow->mTop, render(testing::_)).Times(testing::AtLeast(1));
    EXPECT_CALL(*mTestWindow->mCenter, render(testing::_)).Times(testing::AtLeast(1));
    EXPECT_CALL(*mTestWindow->mBottom, render(testing::_)).Times(testing::Exactly(0));
    ON_CALL(*mTestWindow->mBottom, render(testing::_)).WillByDefault([] {
        // place for a breakpoint.
        GTEST_FAIL();
    });

    uitest::frame();
}

/**
 * Checks that in centered of the scrollarea, both top and bottom views are not rendered.
 */
TEST_F(UIRenderOptimizationTest, CenterOfScrollArea) {
    mTestWindow->mScroll->scroll({0, 100});

    EXPECT_CALL(*mTestWindow->mTop, render(testing::_)).Times(testing::Exactly(0));
    EXPECT_CALL(*mTestWindow->mCenter, render(testing::_)).Times(testing::AtLeast(1));
    EXPECT_CALL(*mTestWindow->mBottom, render(testing::_)).Times(testing::Exactly(0));
    ON_CALL(*mTestWindow->mTop, render(testing::_)).WillByDefault([] {
        // place for a breakpoint.
        GTEST_FAIL();
    });
    ON_CALL(*mTestWindow->mBottom, render(testing::_)).WillByDefault([] {
        // place for a breakpoint.
        GTEST_FAIL();
    });

    uitest::frame();
}

/**
 * Checks that in the end of the scrollarea, top view is not rendered.
 */
TEST_F(UIRenderOptimizationTest, EndOfScrollArea) {
    mTestWindow->mScroll->scroll({0, 10000});

    EXPECT_CALL(*mTestWindow->mTop, render(testing::_)).Times(testing::Exactly(0));
    EXPECT_CALL(*mTestWindow->mCenter, render(testing::_)).Times(testing::AtLeast(1));
    EXPECT_CALL(*mTestWindow->mBottom, render(testing::_)).Times(testing::AtLeast(0));
    ON_CALL(*mTestWindow->mTop, render(testing::_)).WillByDefault([] {
        // place for a breakpoint.
        GTEST_FAIL();
    });

    uitest::frame();
}

namespace {
class InvalidAreaWindow: public AWindow {
public:
    using AWindow::AWindow;
    using AWindow::getInvalidArea;
    using AWindow::resetInvalidArea;
};

class UIRenderOptimizationTransformTest: public testing::UITest {
protected:
    void SetUp() override {
        UITest::SetUp();

        mWindow = _new<InvalidAreaWindow>("Transform", 600_dp, 400_dp);
        mWindow->setContents(Centered {
            mMoved = _new<ViewMock>() AUI_OVERRIDE_STYLE {
                ass::FixedSize { 50_px },
                ass::TransformOffset { 150_px, 0_px },
            },
            mContainer = Centered {
                mNested = _new<ViewMock>() AUI_OVERRIDE_STYLE { ass::FixedSize { 50_px } },
            } AUI_OVERRIDE_STYLE { ass::TransformOffset { -150_px, 0_px } },
        });
        mWindow->show();
        uitest::frame();
        testing::Mock::VerifyAndClearExpectations(mMoved.get());
        testing::Mock::VerifyAndClearExpectations(mNested.get());
    }

    void TearDown() override {
        mMoved = nullptr;
        mNested = nullptr;
        mContainer = nullptr;
        mWindow = nullptr;
        UITest::TearDown();
    }

    _<InvalidAreaWindow> mWindow;
    _<ViewMock> mMoved;
    _<ViewMock> mNested;
    _<AView> mContainer;
};
}

/**
 * A view moved by a transform far from its layout position is not culled when only the area it is shown at is redrawn.
 */
TEST_F(UIRenderOptimizationTransformTest, TransformedViewIsRenderedOnPartialRedraw) {
    EXPECT_CALL(*mMoved, render(testing::_)).Times(testing::AtLeast(1));
    mMoved->redraw();
    uitest::frame();
}

/**
 * Same for a child of a transformed container.
 */
TEST_F(UIRenderOptimizationTransformTest, ChildOfTransformedViewIsRenderedOnPartialRedraw) {
    EXPECT_CALL(*mNested, render(testing::_)).Times(testing::AtLeast(1));
    mWindow->resetInvalidArea();
    mNested->redraw();

    // the area it is shown at, not the one the layout has put it at
    const auto area = mWindow->getInvalidArea();
    ASSERT_TRUE(area);
    EXPECT_LE(area->p1.x, mNested->getPositionInWindow().x - 150);
    EXPECT_LE(area->p2.x, mNested->getPositionInWindow().x - 150 + 50 + 8);
    uitest::frame();
}

/**
 * Changing a transform invalidates both the area the view leaves and the area it moves to.
 */
TEST_F(UIRenderOptimizationTransformTest, ChangingTransformInvalidatesOldAndNewAreas) {
    mWindow->resetInvalidArea();
    const auto position = mMoved->getPositionInWindow();
    mMoved->setCustomStyle({ ass::FixedSize { 50_px }, ass::TransformOffset { -150_px, 100_px } });

    const auto area = mWindow->getInvalidArea();
    ASSERT_TRUE(area);
    EXPECT_LE(area->p1.x, position.x - 150);
    EXPECT_GE(area->p2.x, position.x + 150 + 50);
    EXPECT_GE(area->p2.y, position.y + 100 + 50);
}
