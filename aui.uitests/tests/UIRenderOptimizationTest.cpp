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
#include <AUI/View/ARedrawBoundary.h>
#include <AUI/View/APageView.h>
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

namespace {
/**
 * The window has to compose again no more than the view's area (with the margin AView::redraw adds).
 */
testing::AssertionResult invalidAreaIsWithin(const AOptional<ARect<int>>& area, const _<AView>& view) {
    if (!area) {
        return testing::AssertionFailure() << "nothing to compose";
    }
    constexpr int MARGIN = 8;
    const auto p1 = view->getPositionInWindow() - MARGIN;
    const auto p2 = view->getPositionInWindow() + view->getSize() + MARGIN;
    if (glm::any(glm::lessThan(area->p1, p1)) || glm::any(glm::greaterThan(area->p2, p2))) {
        return testing::AssertionFailure() << "the window composes " << area->p1 << " - " << area->p2
                                           << " for a view at " << view->getPositionInWindow() << " sized "
                                           << view->getSize();
    }
    return testing::AssertionSuccess();
}
}   // namespace

namespace {
class UIRenderOptimizationScrollTextureTest: public testing::UITest {
protected:
    static constexpr int ROW_HEIGHT = 20;
    static constexpr int ROW_COUNT = 50;
    static constexpr int VIEWPORT_SIZE = 200;   // large enough for AScrollAreaViewport to render to a texture

    void SetUp() override {
        UITest::SetUp();

        auto rows = _new<AViewContainer>();
        rows->setLayout(std::make_unique<AVerticalLayout>());
        for (int i = 0; i < ROW_COUNT; ++i) {
            auto row = _new<testing::NiceMock<ViewMock>>();
            row->setCustomStyle({ ass::FixedSize { 100_px, AMetric(ROW_HEIGHT, AMetric::T_PX) } });
            rows->addView(row);
            mRows << row;
        }

        mWindow = _new<InvalidAreaWindow>("ScrollTexture", 400_dp, 400_dp);
        mWindow->setContents(Centered {
            mScroll = AScrollArea::Builder().withContents(rows).build() AUI_OVERRIDE_STYLE {
                ass::FixedSize(AMetric(VIEWPORT_SIZE, AMetric::T_PX)),
            },
        });
        mWindow->show();
        AUI_REPEAT(2) { uitest::frame(); }
        for (const auto& row : mRows) {
            testing::Mock::VerifyAndClearExpectations(row.get());
        }
    }

    void TearDown() override {
        mRows.clear();
        mScroll = nullptr;
        mWindow = nullptr;
        UITest::TearDown();
    }

    _<InvalidAreaWindow> mWindow;
    _<AScrollArea> mScroll;
    AVector<_<testing::NiceMock<ViewMock>>> mRows;
};
}

/**
 * The viewport of a scroll area is rendered to a texture. Scrolling should shift the pixels already in the texture and
 * render only the strip that came into view. Rows that were visible before the scroll and stay visible after it must
 * not be rendered again.
 */
TEST_F(UIRenderOptimizationScrollTextureTest, ScrollDoesNotRerenderVisibleRows) {
    constexpr int SCROLL_BY = ROW_HEIGHT;   // one row up; row 10 comes into view at the bottom

    // rows 1..7 stay in view, far from the exposed strip (and from its 8px margin)
    for (int i = 1; i <= 7; ++i) {
        EXPECT_CALL(*mRows[i], render(testing::_)).Times(0);
    }
    // the row that came into view is drawn
    EXPECT_CALL(*mRows[VIEWPORT_SIZE / ROW_HEIGHT], render(testing::_)).Times(testing::AtLeast(1));

    mScroll->scroll(0, SCROLL_BY);
    ASSERT_EQ(mScroll->scroll().y, SCROLL_BY);
    AUI_REPEAT(2) { uitest::frame(); }
}

/**
 * A redraw inside the viewport makes the window compose again the area of the view, not the whole viewport.
 */
TEST_F(UIRenderOptimizationScrollTextureTest, RedrawInsideComposesOnlyItsArea) {
    mWindow->resetInvalidArea();
    mRows[3]->redraw();
    EXPECT_TRUE(invalidAreaIsWithin(mWindow->getInvalidArea(), mRows[3]));
}

/**
 * Scrolling moves every pixel of the viewport, so the window composes all of it again.
 */
TEST_F(UIRenderOptimizationScrollTextureTest, ScrollComposesWholeViewport) {
    mWindow->resetInvalidArea();
    mScroll->scroll(0, ROW_HEIGHT);
    const auto area = mWindow->getInvalidArea();
    ASSERT_TRUE(area);
    EXPECT_LE(area->p1.y, mScroll->getPositionInWindow().y);
    EXPECT_GE(area->p2.y, mScroll->getPositionInWindow().y + VIEWPORT_SIZE);
    EXPECT_LE(area->p1.x, mRows[1]->getPositionInWindow().x);
    EXPECT_GE(area->p2.x, mRows[1]->getPositionInWindow().x + mRows[1]->getSize().x);
}

namespace {
class UIRedrawBoundaryTest: public testing::UITest {
protected:
    void SetUp() override {
        UITest::SetUp();

        mWindow = _new<InvalidAreaWindow>("RedrawBoundary", 400_dp, 400_dp);
        mWindow->setContents(Centered {
            mOuter = Centered {
                mBoundary = RedrawBoundary {
                    .content = Vertical {
                        mTop = _new<testing::NiceMock<ViewMock>>()
                            AUI_OVERRIDE_STYLE { ass::FixedSize { 100_px, 50_px } },
                        _new<AView>() AUI_OVERRIDE_STYLE { ass::FixedSize { 100_px, 50_px } },
                        mBottom = _new<testing::NiceMock<ViewMock>>()
                            AUI_OVERRIDE_STYLE { ass::FixedSize { 100_px, 50_px } },
                    },
                },
            },
        });
        mWindow->show();
        AUI_REPEAT(2) { uitest::frame(); }
        testing::Mock::VerifyAndClearExpectations(mTop.get());
        testing::Mock::VerifyAndClearExpectations(mBottom.get());
    }

    void TearDown() override {
        mTop = nullptr;
        mBottom = nullptr;
        mBoundary = nullptr;
        mOuter = nullptr;
        mWindow = nullptr;
        UITest::TearDown();
    }

    _<InvalidAreaWindow> mWindow;
    _<AView> mOuter;
    _<AView> mBoundary;
    _<testing::NiceMock<ViewMock>> mTop;
    _<testing::NiceMock<ViewMock>> mBottom;
};
}

/**
 * A redraw of a parent draws the texture of the boundary instead of rendering its contents again.
 */
TEST_F(UIRedrawBoundaryTest, ParentRedrawDoesNotRenderContents) {
    EXPECT_CALL(*mTop, render(testing::_)).Times(0);
    EXPECT_CALL(*mBottom, render(testing::_)).Times(0);
    mOuter->redraw();
    AUI_REPEAT(2) { uitest::frame(); }
}

/**
 * A redraw inside the boundary renders again only the invalidated area of the texture.
 */
TEST_F(UIRedrawBoundaryTest, ChildRedrawRendersOnlyItsArea) {
    EXPECT_CALL(*mTop, render(testing::_)).Times(testing::AtLeast(1));
    EXPECT_CALL(*mBottom, render(testing::_)).Times(0);
    mTop->redraw();
    AUI_REPEAT(2) { uitest::frame(); }
}

/**
 * A redraw inside the boundary makes the window compose again the area of the view, not the whole boundary.
 */
TEST_F(UIRedrawBoundaryTest, ChildRedrawComposesOnlyItsArea) {
    mWindow->resetInvalidArea();
    mTop->redraw();
    EXPECT_TRUE(invalidAreaIsWithin(mWindow->getInvalidArea(), mTop));
}

/**
 * A view that requests a redraw while it's rendered (an animation, i.e., ASpineView) is rendered in every frame: the
 * request is not dropped together with the area the boundary has just redrawn.
 */
TEST_F(UIRedrawBoundaryTest, RedrawRequestedWhileRenderingRendersAgain) {
    ON_CALL(*mTop, render(testing::_)).WillByDefault([&](ARenderContext) { mTop->redraw(); });
    EXPECT_CALL(*mTop, render(testing::_)).Times(testing::AtLeast(3));
    mTop->redraw();
    AUI_REPEAT(3) { uitest::frame(); }
}

/**
 * The contents are rendered once the boundary is shown.
 */
TEST_F(UIRedrawBoundaryTest, ContentsAreLaidOut) {
    EXPECT_EQ(mBoundary->getSize(), glm::ivec2(100, 150));
    EXPECT_EQ(mBottom->getPositionInWindow() - mBoundary->getPositionInWindow(), glm::ivec2(0, 100));
}

namespace {
class UIHiddenPageRedrawTest: public testing::UITest {
protected:
    void SetUp() override {
        UITest::SetUp();

        mWindow = _new<InvalidAreaWindow>("Pages", 400_dp, 400_dp);
        mPages = _new<APageView>();
        mPages->addPage(Centered {
            mShown = _new<testing::NiceMock<ViewMock>>() AUI_OVERRIDE_STYLE { ass::FixedSize { 100_px } },
        });
        mPages->addPage(Centered {
            mHidden = _new<testing::NiceMock<ViewMock>>() AUI_OVERRIDE_STYLE { ass::FixedSize { 100_px } },
        });
        mWindow->setContents(Centered { mPages });
        mWindow->show();
        AUI_REPEAT(2) { uitest::frame(); }
        testing::Mock::VerifyAndClearExpectations(mShown.get());
        testing::Mock::VerifyAndClearExpectations(mHidden.get());
        mWindow->resetInvalidArea();
    }

    void TearDown() override {
        mShown = nullptr;
        mHidden = nullptr;
        mPages = nullptr;
        mWindow = nullptr;
        UITest::TearDown();
    }

    _<InvalidAreaWindow> mWindow;
    _<APageView> mPages;
    _<testing::NiceMock<ViewMock>> mShown;
    _<testing::NiceMock<ViewMock>> mHidden;
};
}

/**
 * A view on a hidden page is not on screen: its redraw must not make the window draw the page that is shown there.
 */
TEST_F(UIHiddenPageRedrawTest, RedrawOnHiddenPageDrawsNothing) {
    ASSERT_FALSE(mWindow->isFrameScheduled());
    mHidden->redraw();
    EXPECT_FALSE(mWindow->getInvalidArea());
    // uitest::frame() draws a frame anyway, so check that the window does not ask for one
    EXPECT_FALSE(mWindow->isFrameScheduled());
}

/**
 * Switching pages draws the page that is shown now.
 */
TEST_F(UIHiddenPageRedrawTest, SwitchingPageDrawsIt) {
    EXPECT_CALL(*mShown, render(testing::_)).Times(0);
    EXPECT_CALL(*mHidden, render(testing::_)).Times(testing::AtLeast(1));
    mPages->setPageId(1);
    EXPECT_TRUE(mWindow->getInvalidArea());
    AUI_REPEAT(2) { uitest::frame(); }
}

/**
 * Hiding a view makes the window draw the area it leaves, or its pixels would stay on screen.
 */
TEST_F(UIHiddenPageRedrawTest, HidingViewDrawsAreaItLeaves) {
    mShown->setVisibility(Visibility::INVISIBLE);
    EXPECT_TRUE(invalidAreaIsWithin(mWindow->getInvalidArea(), mShown));
    EXPECT_TRUE(mWindow->getInvalidArea());
}

/**
 * A scroll area on a hidden page does not update its texture: it is updated when the page is shown.
 */
TEST_F(UIHiddenPageRedrawTest, ScrollAreaOnHiddenPageDrawsNothing) {
    auto row = _new<testing::NiceMock<ViewMock>>();
    row->setCustomStyle({ ass::FixedSize { 300_px } });
    mPages->addPage(Centered {
        AScrollArea::Builder().withContents(Centered { row }).build() AUI_OVERRIDE_STYLE { ass::FixedSize { 200_px } },
    });
    AUI_REPEAT(2) { uitest::frame(); }
    testing::Mock::VerifyAndClearExpectations(row.get());

    EXPECT_CALL(*row, render(testing::_)).Times(0);
    row->redraw();
    AUI_REPEAT(2) { uitest::frame(); }
    testing::Mock::VerifyAndClearExpectations(row.get());

    EXPECT_CALL(*row, render(testing::_)).Times(testing::AtLeast(1));
    mPages->setPageId(2);
    AUI_REPEAT(2) { uitest::frame(); }
}
