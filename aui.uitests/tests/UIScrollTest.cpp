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

#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Margin.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Event/APointerPressedEvent.h>
#include <AUI/Event/APointerReleasedEvent.h>
#include <AUI/View/ALabel.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AScrollArea.h>
#include <gmock/gmock.h>

using namespace aui;

class MockedViewContainer: public AViewContainer {
public:
    MockedViewContainer() {
        connect(geometryChanged, this, [this](glm::ivec2, glm::ivec2 size) {
            onSizeChanged(size);
        });

        setContents(
            Vertical {} += {
                mBigContent = _new<ALabel>("Content") AUI_OVERRIDE_STYLE { ass::MinSize{ {}, 300_dp }, ass::Margin { 8_dp } },
                mBottomLabel = _new<ALabel>("Bottom") AUI_OVERRIDE_STYLE { ass::Margin { 8_dp } },
            }
        );
        *this << ".container";
        setCustomStyle({ ass::BackgroundSolid{ AColor::BLUE } });
    
        EXPECT_CALL(*this, onSizeChanged(testing::_)).Times(testing::AtLeast(1));
    }

    MOCK_METHOD(void, onSizeChanged, (glm::ivec2));
    _<ALabel> mBigContent;
    _<ALabel> mBottomLabel;
};

class UIScrollTest: public testing::UITest {
public:
protected:

    class TestWindow: public AWindow {
    public:
        TestWindow(): AWindow("Test window", 200_dp, 100_dp) {
            setContent(*this, ScrollArea { .modifier = ass::FixedSize { 180_dp, 80_dp }, .state = mScrollArea } += {
                mMockedContainer = _new<MockedViewContainer>(),
            });
        }
        _<AScrollAreaState> mScrollArea = _new<AScrollAreaState>();
        _<MockedViewContainer> mMockedContainer;
    };
    _<TestWindow> mTestWindow;


    void SetUp() override {
        UITest::SetUp();

        // prepare the window
        mTestWindow = _new<TestWindow>();
        mTestWindow->show();
    }

    void TearDown() override {
        // delete mocked objects
        mTestWindow->removeAllViews();
        AThread::processMessages();
        UITest::TearDown();
    }
};

// [scroll]
TEST_F(UIScrollTest, ContainedViewExpanded) {
    By::name(".scroll-area").perform(scroll({0, 500}));
    (By::name(".container") | By::name(".scroll-area")).check(areBottomAligned());
}
// [scroll]

TEST_F(UIScrollTest, ScrollTo1) {
    uitest::frame();
    By::text("Bottom").check(isBottomBelowBottomOf(By::name(".scroll-viewport")));
    mTestWindow->mScrollArea->scrollTo(mTestWindow->mMockedContainer->mBottomLabel);
    (By::text("Bottom") | By::name(".scroll-viewport")).check(areBottomAligned());
}

TEST_F(UIScrollTest, ScrollTo2) {
    uitest::frame();
    mTestWindow->mScrollArea->scrollTo(mTestWindow->mMockedContainer->mBottomLabel);
    By::text("Content").check(isTopAboveTopOf(By::name(".scroll-area")), "first check");
    mTestWindow->mScrollArea->scrollTo(mTestWindow->mMockedContainer->mBigContent);
    By::text("Content").check(uitest::impl::not$(isTopAboveTopOf(By::name(".scroll-area"))), "second check");
}


namespace {
class TestScrollbar final : public AView {
public:
    TestScrollbar(_<AScrollAreaState> state, ALayoutDirection direction)
        : mState(std::move(state)), mDirection(direction) {
        setFixedSize(isVertical() ? glm::ivec2 { 10, 0 } : glm::ivec2 { 0, 10 });
        setExpanding(isVertical() ? glm::ivec2 { 0, 1 } : glm::ivec2 { 1, 0 });
        connect(axis().metrics().changed, this, [this](const ScrollMetrics& metrics) {
            thumbPosition = metrics.position;
        });
    }

    bool consumesClick(const glm::ivec2&) override { return true; }

    void onPointerPressed(const APointerPressedEvent& event) override {
        AView::onPointerPressed(event);
        mDragging = true;
    }

    void onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) override {
        AView::onPointerMove(pos, event);
        if (mDragging) {
            const auto length = isVertical() ? getHeight() : getWidth();
            const auto coordinate = isVertical() ? pos.y : pos.x;
            axis().scrollTo(int(coordinate / std::max(length, 1) * axis().metrics()->maximum()));
        }
    }

    void onPointerReleased(const APointerReleasedEvent& event) override {
        AView::onPointerReleased(event);
        mDragging = false;
    }

    int thumbPosition = 0;

private:
    _<AScrollAreaState> mState;
    ALayoutDirection mDirection;
    [[nodiscard]] bool isVertical() const { return mDirection == ALayoutDirection::VERTICAL; }
    bool mDragging = false;

    AScrollAxis& axis() { return isVertical() ? mState->vertical : mState->horizontal; }
};
}   // namespace

using UIScrollChrome = testing::UITest;

TEST_F(UIScrollChrome, CustomFrameAndScrollbars) {
    auto window = _new<AWindow>("Custom scroll area", 200_dp, 100_dp);
    window->show();
    auto state = _new<AScrollAreaState>();
    _<TestScrollbar> horizontal, vertical;
    auto content = _new<AView>() AUI_OVERRIDE_STYLE { ass::FixedSize { 400_px, 400_px } };
    auto area = makeScrollArea(
        content, { .state = state },
        [&](const _<AView>& viewport, const _<AScrollAreaState>& scrollState) -> _<AView> {
            auto frame = _new<AViewContainer>();
            frame->setLayout(std::make_unique<AAdvancedGridLayout>(2, 2));
            frame->setExpanding();
            frame->setModifier(Modifier {} | ass::Padding { 5_px });
            frame->addView(viewport);
            frame->addView(vertical = _new<TestScrollbar>(scrollState, ALayoutDirection::VERTICAL));
            frame->addView(horizontal = _new<TestScrollbar>(scrollState, ALayoutDirection::HORIZONTAL));
            return frame;
        });
    area->setModifier(Modifier {} | ass::FixedSize { 180_dp, 80_dp });
    setContent(*window, area);
    uitest::frame();
    ASSERT_GT(state->horizontal.metrics()->maximum(), 0);
    ASSERT_GT(state->vertical.metrics()->maximum(), 0);

    const auto originalContentPos = content->getPositionInWindow();
    area->onScroll(AScrollEvent { .origin = { 25, 25 }, .delta = { 20, 40 } });
    EXPECT_EQ(horizontal->thumbPosition, 20);
    EXPECT_EQ(vertical->thumbPosition, 40);
    EXPECT_EQ(content->getPositionInWindow(), originalContentPos - glm::ivec2(20, 40));

    auto dragToEnd = [&](const _<TestScrollbar>& bar) {
        const auto start = bar->getPositionInWindow() + glm::ivec2(1);
        const auto end = bar->getPositionInWindow() + bar->getSize() + glm::ivec2(2);
        const auto pointer = APointerIndex::button(AInput::LBUTTON);
        window->onPointerPressed({ .position = start, .pointerIndex = pointer });
        window->onPointerMove(end, { .pointerIndex = pointer });
        window->onPointerReleased({ .position = end, .pointerIndex = pointer });
    };
    dragToEnd(vertical);
    dragToEnd(horizontal);
    EXPECT_EQ(state->horizontal.metrics()->position, state->horizontal.metrics()->maximum());
    EXPECT_EQ(state->vertical.metrics()->position, state->vertical.metrics()->maximum());
    EXPECT_EQ(content->getPositionInWindow(),
              originalContentPos - glm::ivec2(horizontal->thumbPosition, vertical->thumbPosition));
}
