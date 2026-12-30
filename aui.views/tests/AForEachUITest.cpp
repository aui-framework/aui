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
#include <range/v3/view/iota.hpp>
#include <AUI/View/AForEachUI.h>
#include <AUI/View/AScrollArea.h>

namespace {

class FixedRowView : public AView {
public:
    explicit FixedRowView(glm::ivec2 size, int index = 0) : index(index), mSize(size) {}

    const int index;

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

}   // namespace

TEST(AForEachUI, ComponentOwnsLayoutAndReactiveModifier) {
    auto show = _new<AProperty<bool>>(true);
    const AVector<int> items = { 1, 2, 3 };
    auto rows = aui::WordWrap {
        .modifier = AUI_REACT(aui::Modifier {} | (**show ? Visibility::VISIBLE : Visibility::GONE)),
    } += AUI_FOR(item, items) {
        return _new<FixedRowView>(glm::ivec2(40, 20), item);
    };
    static_assert(std::same_as<decltype(rows), _<AForEachUI<int>>>);
    ASSERT_NE(dynamic_cast<AWordWrappingLayout*>(rows->getLayout().get()), nullptr);
    rows->layout({ 0, 0 }, { 90, 100 });
    ASSERT_EQ(rows->getViews().size(), items.size());
    EXPECT_GT(rows->getViews()[2]->getPosition().y, rows->getViews()[0]->getPosition().y);
    EXPECT_EQ(rows->getVisibility(), Visibility::VISIBLE);
    *show = false;
    EXPECT_EQ(rows->getVisibility(), Visibility::GONE);
}

TEST(AForEachUI, WordWrapPreservesExistingCellsWhenPrepending) {
    auto first = _new<FixedRowView>(glm::ivec2(40, 20));
    auto second = _new<FixedRowView>(glm::ivec2(40, 20));
    AWordWrappingLayout layout;
    layout.addView(second, std::nullopt);
    layout.addView(first, 0);
    layout.layout(0, 0, 90, 100);
    EXPECT_EQ(first->getPosition().x, 0);
    EXPECT_EQ(second->getPosition().x, 40);
}

TEST(AForEachUI, MaterializesWholeFiniteModelWithoutViewport) {
    const AVector<int> items = { 1, 2, 3, 4, 5 };
    std::size_t created = 0;

    auto forEach = aui::Vertical {} += AUI_FOR_EX(i, items, &) {
        ++created;
        return _new<FixedRowView>(glm::ivec2(150, 20));
    };

    forEach->layout({ 0, 0 }, { 150, 200 });

    EXPECT_EQ(created, items.size());
    EXPECT_EQ(forEach->getViews().size(), items.size());
}

TEST(AForEachUI, RepeatedMeasurementWithoutViewportKeepsViews) {
    const AVector<int> items = { 1, 2, 3, 4, 5 };
    std::size_t created = 0;

    auto forEach = aui::Vertical {} += AUI_FOR_EX(i, items, &) {
        ++created;
        return _new<FixedRowView>(glm::ivec2(150, 20));
    };

    forEach->layout({ 0, 0 }, { 150, 200 });
    ASSERT_EQ(created, items.size());

    // measuring with unlimited block axis (as done by parents and by the window) must not recreate the views, otherwise
    // the freshly created views are never laid out.
    forEach->measure(AConstraints {});
    forEach->measure(AConstraints {});
    forEach->layout({ 0, 0 }, { 150, 200 });

    EXPECT_EQ(created, items.size());
    ASSERT_EQ(forEach->getViews().size(), items.size());
    EXPECT_EQ(forEach->getViews()[1]->getPosition().y, 20);
}

TEST(AForEachUI, ScrollAreaMaterializesOnlyInitialLazyWindow) {
    AVector<int> items;
    items.reserve(1000);
    for (int i = 0; i < 1000; ++i) {
        items << i;
    }

    std::size_t created = 0;

    auto state = _new<aui::AScrollAreaState>();
    auto scrollArea = aui::ScrollArea { .state = state } += {
        aui::Vertical {} += AUI_FOR_EX(i, items, &) {
            ++created;
            return _new<FixedRowView>(glm::ivec2(150, 20));
        },
    };

    scrollArea->layout({ 0, 0 }, { 150, 200 });

    EXPECT_GT(created, 0u);
    EXPECT_LT(created, 100u);
    EXPECT_GT(state->vertical.metrics()->maximum(), 0);
    const auto& frame = _cast<AViewContainer>(scrollArea->getViews().at(0));
    EXPECT_TRUE(bool(frame->getViews().at(1)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
}

TEST(AForEachUI, SimultaneousScrollInflatesBothLists) {
    auto first = _new<aui::AScrollAreaState>();
    auto second = _new<aui::AScrollAreaState>();
    auto list = [](const _<aui::AScrollAreaState>& state) {
        return aui::ScrollArea { .state = state } += {
            aui::Vertical {} += AUI_FOR(i, ranges::views::iota(0, 200)) {
                return _new<FixedRowView>(glm::ivec2(150, 20));
            },
        };
    };
    auto left = list(first);
    auto right = list(second);
    left->layout({ 0, 0 }, { 150, 200 });
    right->layout({ 0, 0 }, { 150, 200 });

    auto initial = first->vertical.metrics()->maximum();
    ASSERT_GT(initial, 0);
    first->vertical.scrollTo(initial);
    second->vertical.scrollTo(initial);
    AThread::processMessages();
    left->layout({ 0, 0 }, { 150, 200 });
    right->layout({ 0, 0 }, { 150, 200 });
    EXPECT_GT(first->vertical.metrics()->maximum(), initial);
    EXPECT_GT(second->vertical.metrics()->maximum(), initial);
}

TEST(AForEachUI, InfiniteRangeStaysBoundedWhileScrollingDownAndBack) {
    auto state = _new<aui::AScrollAreaState>();
    auto rows = aui::Vertical {} += AUI_FOR(i, ranges::views::ints) {
        if (i > 1000) {
            throw AException("Scrolled beyond the lazy window");
        }
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    auto area = aui::ScrollArea { .state = state } += {
        rows,
    };
    area->layout({ 0, 0 }, { 150, 200 });

    auto scrollTo = [&](int position) {
        state->vertical.scrollTo(position);
        AThread::processMessages();
        area->layout({ 0, 0 }, { 150, 200 });
        ASSERT_FALSE(rows->getViews().empty());
        EXPECT_LT(rows->getViews().size(), 150u);
    };
    auto first = [&] { return _cast<FixedRowView>(rows->getViews().first())->index; };
    for (int step = 0; step < 10; ++step) {
        scrollTo(state->vertical.metrics()->maximum());
    }
    EXPECT_GT(first(), 0);
    for (int step = 0; step < 12 && first() != 0; ++step) {
        scrollTo(0);
    }
    EXPECT_EQ(first(), 0);
}

TEST(AForEachUI, AppendingPageKeepsVisibleRows) {
    auto items = _new<AProperty<AVector<int>>>();
    *items = AVector<int>::generate(300, [](size_t i) { return static_cast<int>(i); });
    auto state = _new<aui::AScrollAreaState>();
    auto rows = aui::Vertical {} += AUI_FOR(i, **items) {
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    rows->setKeyFunction([](int i) { return i; });
    auto area = aui::ScrollArea { .state = state } += {
        rows,
    };
    area->layout({ 0, 0 }, { 150, 200 });
    for (int step = 0; step < 6; ++step) {
        state->vertical.scrollTo(state->vertical.metrics()->maximum());
        AThread::processMessages();
        area->layout({ 0, 0 }, { 150, 200 });
    }
    ASSERT_FALSE(rows->getViews().empty());
    auto first = rows->getViews().first();
    ASSERT_GT(_cast<FixedRowView>(first)->index, 0);
    const auto position = first->getPositionInWindow();
    items->writeScope()->push_back(300);
    AThread::processMessages();
    area->layout({ 0, 0 }, { 150, 200 });
    ASSERT_FALSE(rows->getViews().empty());
    EXPECT_EQ(rows->getViews().first(), first);
    EXPECT_EQ(first->getPositionInWindow(), position);
}

TEST(AForEachUI, InfiniteRangeWithZeroHeightRowsTerminates) {
    auto rows = aui::Vertical {} += AUI_FOR(i, ranges::views::ints) {
        if (i > 500) {
            throw AException("Cannot fill a viewport with zero-height rows");
        }
        return _new<FixedRowView>(glm::ivec2(150, 0));
    };
    auto area = aui::ScrollArea {} += {
        rows,
    };
    area->layout({ 0, 0 }, { 150, 200 });
    EXPECT_LT(rows->getViews().size(), 500u);
}

TEST(AForEachUI, HorizontalRangeUsesHorizontalScroll) {
    auto state = _new<aui::AScrollAreaState>();
    auto rows = aui::Horizontal {} += AUI_FOR(i, ranges::views::ints) {
        if (i > 500) {
            throw AException("Scrolled beyond the horizontal window");
        }
        return _new<FixedRowView>(glm::ivec2(20, 1'000), i);
    };
    auto area = aui::ScrollArea { .state = state } += {
        rows,
    };
    area->layout({ 0, 0 }, { 200, 150 });
    const auto initial = state->horizontal.metrics()->maximum();
    ASSERT_GT(initial, 0);
    state->horizontal.scrollTo(initial);
    AThread::processMessages();
    area->layout({ 0, 0 }, { 200, 150 });
    EXPECT_GT(state->horizontal.metrics()->maximum(), initial);
}

TEST(AForEachUI, ResizingViewportInflatesAdditionalRows) {
    auto rows = aui::Vertical {} += AUI_FOR(i, ranges::views::iota(0, 200)) {
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    auto area = aui::ScrollArea {} += {
        rows,
    };
    area->layout({ 0, 0 }, { 150, 100 });
    area->layout({ 0, 0 }, { 150, 1'600 });
    EXPECT_GE(rows->getViews().size(), 80u);
    EXPECT_LT(rows->getViews().size(), 200u);
}

TEST(AForEachUI, LoadingPagesDoesNotIncreaseTheWindowMinimumHeight) {
    auto items = _new<AProperty<AVector<int>>>();
    auto state = _new<aui::AScrollAreaState>();
    auto rows = aui::Vertical {} += AUI_FOR(i, **items) {
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    auto area = aui::ScrollArea { .state = state } += {
        aui::Vertical {} += {
            rows,
            _new<FixedRowView>(glm::ivec2(150, 16)),
        },
    };
    area->layout({ 0, 0 }, { 150, 200 });
    const auto minimum = area->measure(AConstraints::fixedInline(150)).y;
    *items = AVector<int>::generate(100, [](size_t i) { return static_cast<int>(i); });
    area->layout({ 0, 0 }, { 150, 200 });
    EXPECT_EQ(area->measure(AConstraints::fixedInline(150)).y, minimum);
    EXPECT_LE(minimum, 200);
    EXPECT_GT(state->vertical.metrics()->maximum(), 0);
}

TEST(AForEachUI, RemovingLastLazyListRestoresNaturalHeight) {
    auto content = _new<AViewContainer>();
    content->setLayout(std::make_unique<AVerticalLayout>());
    auto rows = aui::Vertical {} += AUI_FOR(i, ranges::views::iota(0, 100)) {
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    content->addView(rows);
    auto area = aui::ScrollArea {} += {
        content,
    };
    area->layout({ 0, 0 }, { 150, 200 });
    EXPECT_LE(area->measure(AConstraints::fixedInline(150)).y, 200);
    content->setViews({ _new<FixedRowView>(glm::ivec2(150, 800)) });
    EXPECT_EQ(area->measure(AConstraints::fixedInline(150)).y, 800);
}

TEST(AForEachUI, InfiniteModelRequiresAViewportBeforeCreatingRows) {
    std::size_t created = 0;
    auto rows = aui::Vertical {} += AUI_FOR_EX(i, ranges::views::ints, &) {
        if (++created > 4) {
            throw std::runtime_error("Tried to materialize an infinite range");
        }
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    EXPECT_THROW((void)rows->measure({}), AException);
    EXPECT_THROW((void)rows->computeMinMaxAxis(-1), AException);
    EXPECT_THROW(rows->layout({}, { 150, 200 }), AException);
    EXPECT_EQ(created, 0u);
}

TEST(AForEachUI, AttachingToAScrollAreaAfterAnUnboundedProbeRestoresLazyMeasurement) {
    std::size_t created = 0;
    auto rows = aui::Vertical {} += AUI_FOR_EX(i, ranges::views::ints, &) {
        if (++created > 100) {
            throw std::runtime_error("Exceeded the initial lazy window");
        }
        return _new<FixedRowView>(glm::ivec2(150, 20), i);
    };
    EXPECT_THROW((void)rows->measure(AConstraints::fixedInline(150)), AException);
    auto area = aui::ScrollArea {} += {
        rows,
    };
    area->layout({}, { 150, 200 });
    EXPECT_GE(rows->getViews().size(), 10u);
    EXPECT_LT(created, 100u);
}
