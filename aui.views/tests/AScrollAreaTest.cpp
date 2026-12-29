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

#include <gtest/gtest.h>
#include <AUI/ASS/ASS.h>
#include <AUI/Util/AMetric.h>
#include "ScrollAreaTestHelper.h"
#include <AUI/View/AScrollAreaViewport.h>
#include <AUI/View/AScrollbar.h>

namespace {

class TrackingWrappingView : public AView {
public:
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        const int width = constraints.isUnlimitedInline() ? 200 : constraints.maxInline;
        mLastMeasuredWidth = width;
        if (width > 100) {
            return { width, 20 };
        }
        if (width <= 85) {
            return { width, 80 };
        }
        return { width, 40 };
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = 0,
            .max = 200,
        };
    }

    [[nodiscard]]
    int lastMeasuredWidth() const noexcept {
        return mLastMeasuredWidth;
    }

private:
    int mLastMeasuredWidth = -1;
};

class MinimumWidthView : public AView {
public:
    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = 40,
            .max = 40,
        };
    }
};

class FixedHeightOverflowingWidthView : public AView {
public:
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        const int width = constraints.isUnlimitedInline() ? 150 : constraints.maxInline;
        return { width, 20 };
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = 150,
            .max = 150,
        };
    }
};

class FlexibleWideView : public AView {
public:
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        const int width = constraints.isUnlimitedInline() ? 6000 : constraints.maxInline;
        mLastMeasuredWidth = width;
        return { width, 20 };
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = 0,
            .max = 6000,
        };
    }

    [[nodiscard]]
    int lastMeasuredWidth() const noexcept {
        return mLastMeasuredWidth;
    }

private:
    int mLastMeasuredWidth = -1;
};

class FixedContentView : public AView {
public:
    explicit FixedContentView(glm::ivec2 size) : mSize(size) {}

    glm::ivec2 onIntrinsicMeasure(AConstraints) override { return mSize; }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = mSize.x,
            .max = mSize.x,
        };
    }

private:
    glm::ivec2 mSize;
};

/**
 * @brief Size the view occupies in its parent: its measured size plus its margin.
 * @details
 * measure() applies the view's ASS, hence getMargin() is queried afterwards.
 */
glm::ivec2 marginBoxSize(const _<AView>& view) {
    const auto measured = view->measure(AConstraints {});
    return measured + view->getMargin().occupiedSize();
}

auto makeScrollArea(_<AView> content, aui::contract::In<aui::Modifier> modifier = aui::Modifier {}) {
    return aui::ScrollArea { .modifier = std::move(modifier) } += {
        std::move(content),
    };
}

_<AScrollAreaViewport> viewport(const _<AViewContainer>& area) {
    return _cast<AScrollAreaViewport>(_cast<AViewContainer>(area->getViews().at(0))->getViews().at(0));
}

}   // namespace

TEST(AScrollArea, MeasureGrowsToAvoidVerticalScrollbarWhenHeightIsUnbounded) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content);

    const auto measured = scrollArea->measure({
        .maxInline = 100,
        .maxBlock = -1,
    });

    EXPECT_EQ(measured, glm::ivec2(100, 40));
}

TEST(AScrollArea, MeasureWithUnboundedConstraintsReturnsNaturalContentSize) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content);

    const auto measured = scrollArea->measure({});

    EXPECT_EQ(measured, glm::ivec2(200, 20));
}

TEST(AScrollArea, MeasureWithZeroWidthUsesWrappedContentHeight) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content);

    const auto measured = scrollArea->measure(AConstraints::fixedInline(0));

    EXPECT_EQ(measured, glm::ivec2(0, 80));
}

TEST(AScrollArea, MeasureKeepsBoundedOuterHeightWhenHorizontalOverflowNeedsScrollbars) {
    auto content = _new<FixedHeightOverflowingWidthView>();

    auto scrollArea = makeScrollArea(content);

    const auto measured = scrollArea->measure({
        .maxInline = 100,
        .maxBlock = -1,
    });

    EXPECT_EQ(measured, glm::ivec2(100, 20));
}

TEST(AScrollArea, MeasureWithZeroSizedViewportProbeReturnsMinimumChromeSizePlusPadding) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content, ass::Padding { 7_px, 5_px, 11_px, 3_px });

    // a scrollbar occupies its measured size plus its margin, see ALayout.h "Margins and manual layout".
    const int expectedWidth =
        marginBoxSize(scrollbar(scrollArea, ALayoutDirection::VERTICAL)).x * 2 + scrollArea->getPadding().horizontal();
    const int expectedHeight =
        marginBoxSize(scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)).y * 2 + scrollArea->getPadding().vertical();

    const auto measured = scrollArea->measure({
        .maxInline = 0,
        .maxBlock = 0,
    });

    EXPECT_EQ(measured, glm::ivec2(expectedWidth, expectedHeight));
}

TEST(AScrollArea, MeasureCapsBoundedWidthToNaturalContentWidth) {
    auto content = _new<FixedContentView>(glm::ivec2(200, 200));

    auto scrollArea = makeScrollArea(content);

    EXPECT_EQ(
        scrollArea
            ->measure({
                .maxInline = 40,
                .maxBlock = -1,
            })
            .x,
        40);
    EXPECT_EQ(
        scrollArea
            ->measure({
                .maxInline = 80,
                .maxBlock = -1,
            })
            .x,
        80);
    EXPECT_EQ(
        scrollArea
            ->measure({
                .maxInline = 300,
                .maxBlock = -1,
            })
            .x,
        200);
}

TEST(AScrollArea, LayoutPrefersViewportWidthWhenContentCanShrinkWithoutOverflow) {
    auto content = _new<FlexibleWideView>();

    auto scrollArea = makeScrollArea(content);
    scrollArea->layout({ 0, 0 }, { 100, 40 });

    EXPECT_FALSE(
        bool(scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    EXPECT_EQ(content->lastMeasuredWidth(), 100);
    EXPECT_EQ(content->getWidth(), 100);
}

TEST(AScrollArea, LayoutRespectsPadding) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content, ass::Padding { 7_px, 5_px, 11_px, 3_px });
    scrollArea->layout({ 0, 0 }, { 100, 58 });

    auto scrollViewport = viewport(scrollArea);
    ASSERT_NE(scrollViewport, nullptr);
    EXPECT_EQ(scrollViewport->getPositionInWindow(), glm::ivec2(3, 7));
    EXPECT_EQ(scrollViewport->getSize(), glm::ivec2(92, 40));
    EXPECT_EQ(content->lastMeasuredWidth(), 92);
    EXPECT_EQ(content->getWidth(), 92);
}

TEST(AScrollArea, VerticalOverflowRespectsPadding) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content, ass::Padding { 7_px, 5_px, 11_px, 3_px });
    scrollArea->layout({ 0, 0 }, { 100, 30 });

    EXPECT_TRUE(
        bool(scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    EXPECT_FALSE(
        bool(scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));

    const glm::ivec2 contentBoxSize = glm::ivec2(100, 30) - scrollArea->getPadding().occupiedSize();
    const auto scrollbarMargin = scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getMargin();
    const int viewportWidth =
        contentBoxSize.x - scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getWidth() - scrollbarMargin.horizontal();
    EXPECT_EQ(content->lastMeasuredWidth(), viewportWidth);
    EXPECT_EQ(
        scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getPositionInWindow(),
        glm::ivec2(3 + viewportWidth + scrollbarMargin.left, 7 + scrollbarMargin.top));
    EXPECT_EQ(
        scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getHeight(), contentBoxSize.y - scrollbarMargin.vertical());
}

TEST(AScrollAreaViewport, MeasureUsesContentSize) {
    auto content = _new<TrackingWrappingView>();

    AScrollAreaViewport viewport;
    viewport.setContents(content);

    const auto measured = viewport.measure({
        .maxInline = 100,
        .maxBlock = -1,
    });

    EXPECT_EQ(measured, glm::ivec2(100, 40));
    EXPECT_EQ(content->lastMeasuredWidth(), 100);
}

TEST(AScrollAreaViewport, MeasureWithZeroWidthReturnsZeroViewportSize) {
    auto content = _new<TrackingWrappingView>();

    AScrollAreaViewport viewport;
    viewport.setContents(content);

    const auto measured = viewport.measure(AConstraints::fixedInline(0));

    EXPECT_EQ(measured, glm::ivec2(0, 0));
}

TEST(AScrollArea, VerticalOverflowReducesViewportWidthWithoutHorizontalScroll) {
    auto content = _new<TrackingWrappingView>();

    auto scrollArea = makeScrollArea(content);
    scrollArea->layout({ 0, 0 }, { 100, 30 });

    EXPECT_TRUE(
        bool(scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    EXPECT_FALSE(
        bool(scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));

    const auto scrollbarMargin = scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getMargin();
    const int viewportWidth =
        scrollArea->getWidth() - scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getWidth() -
        scrollbarMargin.horizontal();
    EXPECT_EQ(content->lastMeasuredWidth(), viewportWidth);
    EXPECT_EQ(
        scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getPositionInWindow().x,
        viewportWidth + scrollbarMargin.left);

    // the scrollbar gets exactly the thickness it was measured with; anything less squeezes its handle below
    // ass::MinSize.
    EXPECT_EQ(
        scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getWidth(),
        scrollbar(scrollArea, ALayoutDirection::VERTICAL)
            ->measure(AConstraints::fixedBlock(scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getHeight()))
            .x);
}

TEST(AScrollArea, MinimumWidthContentUsesHorizontalScrollbar) {
    auto content = _new<MinimumWidthView>();
    content->setCustomStyle({ ass::MinSize { AMetric(150, AMetric::T_PX), AMetric(20, AMetric::T_PX) } });

    auto scrollArea = makeScrollArea(content);
    scrollArea->layout({ 0, 0 }, { 100, 40 });

    EXPECT_TRUE(static_cast<bool>(
        scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    EXPECT_FALSE(static_cast<bool>(
        scrollbar(scrollArea, ALayoutDirection::VERTICAL)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    const auto scrollbarMargin = scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getMargin();
    EXPECT_EQ(
        scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getPositionInWindow().y,
        scrollArea->getHeight() - scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getHeight() -
            scrollbarMargin.bottom);

    // the scrollbar's margin box spans the whole width of the scroll area.
    EXPECT_EQ(
        scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getWidth() + scrollbarMargin.horizontal(),
        scrollArea->getWidth());
    EXPECT_EQ(scrollbar(scrollArea, ALayoutDirection::HORIZONTAL)->getPositionInWindow().x, scrollbarMargin.left);
}

TEST(AScrollArea, MaxSizeIsLargerThanMinSize) {
    class SmallView : public AView {
    public:
        SmallView() { setFixedSize({ 200, 200 }); }
    };

    auto scrollArea = makeScrollArea(_new<SmallView>());

    auto minMax = scrollArea->computeMinMaxAxis();

    EXPECT_GT(minMax.max, minMax.min);
}
