// SPDX-License-Identifier: MPL-2.0
#include <AUI/Util/Declarative/Layout.h>
#include <AUI/Common/AProperty.h>
#include <AUI/ASS/Property/Margin.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/Thread/AThread.h>
#include <gtest/gtest.h>

namespace {
using namespace aui;

TEST(DeclarativeLayoutTest, PlacementIsIndependentOfMeasurementAndMovesHitArea) {
    auto offset = _new<AProperty<int>>(0);
    auto child = _new<AView>();
    child->setFixedSize({ 20, 10 });
    int measurements = 0;
    int placements = 0;
    auto host = Layout {
        .measure = [&](const MeasureScope& scope) {
            ++measurements;
            const auto [box] = scope.measure<1>();
            return scope.layout({ 100, box.height() }, [=, &placements](const auto& place) {
                ++placements;
                place(box, { **offset, 0 });
            });
        },
    } += {
        child,
    };
    EXPECT_EQ(host->measure({ 100, 100, 10, 10 }), glm::ivec2(100, 10));
    host->layout({}, { 100, 10 });
    ASSERT_EQ(host->getViewAt({ 2, 2 }), child);
    for (int x = 1; x <= 60; ++x) {
        *offset = x;
        host->layout({}, { 100, 10 });
    }
    EXPECT_EQ(measurements, 1);
    EXPECT_EQ(placements, 61);
    EXPECT_EQ(child->getPosition(), glm::ivec2(60, 0));
    EXPECT_NE(host->getViewAt({ 2, 2 }), child);
    EXPECT_EQ(host->getViewAt({ 62, 2 }), child);
}

TEST(DeclarativeLayoutTest, MarginsPaddingVisibilityAndConstraintChanges) {
    auto title = _new<AView>();
    title->setFixedSize({ 30, 10 });
    title->setModifier(ass::Margin { 4_px, 0_px, 0_px, 3_px });
    auto body = _new<AView>();
    body->setFixedSize({ 12, 12 });
    auto gap = _new<AProperty<int>>(5);
    auto host = Layout {
        .measure = [gap](const MeasureScope& scope) {
            const auto [first, second] = scope.measure<2>();
            const auto y = first.height() + **gap;
            return scope.layout({ std::max(first.width(), second.width()), y + second.height() }, [=](const auto& place) {
                place(first);
                place(second, { 0, y });
            });
        },
    } += {
        title,
        body,
    };
    host->setPadding({ .left = 7, .top = 2 });
    EXPECT_EQ(host->measure({}), glm::ivec2(40, 33));
    host->layout({}, { 40, 33 });
    EXPECT_EQ(title->getPosition(), glm::ivec2(10, 6));
    EXPECT_EQ(title->getSize(), glm::ivec2(30, 10));
    EXPECT_EQ(body->getPosition(), glm::ivec2(7, 21));
    *gap = 2;
    EXPECT_EQ(host->measure({}), glm::ivec2(40, 30));
    title->setVisibility(Visibility::GONE);
    EXPECT_EQ(host->measure({}), glm::ivec2(19, 16));
    EXPECT_EQ(host->measure(AConstraints::fixedInline(50)), glm::ivec2(50, 16));
}

TEST(DeclarativeLayoutTest, ReplacingContentsRebindsThePlacementObserver) {
    auto x = _new<AProperty<int>>(1);
    auto host = _new<AViewContainer>();
    auto child = _new<AView>();
    host->setContents(Layout {
        .measure = [x](const MeasureScope& scope) {
            const auto box = scope.measure(0, AConstraints::fixedInline(10));
            return scope.layout(box.size(), [=](const auto& place) { place(box, { **x, 0 }); });
        },
    } += {
        child,
    });
    host->layout({}, { 40, 40 });
    *x = 9;
    host->layout({}, { 40, 40 });
    EXPECT_EQ(child->getPosition().x, 9);
    EXPECT_EQ(child->getWidth(), 10);
}

TEST(DeclarativeLayoutTest, RejectsRepeatedMeasurementAndStalePlaceables) {
    auto twice = Layout {
        .measure = [](const MeasureScope& scope) {
            const auto box = scope.measure(0);
            return scope.layout(scope.measure(0).size(), [=](const auto& place) { place(box); });
        },
    } += {
        View {},
    };
    EXPECT_THROW((void)twice->measure({}), AException);
    AOptional<Placeable> stale;
    auto host = Layout {
        .measure = [&](const MeasureScope& scope) {
            if (!stale) {
                stale = scope.measure(0);
            }
            return scope.layout({ 10, 10 }, [=](const auto& place) { place(*stale); });
        },
    } += {
        View {},
    };
    host->layout({}, { 10, 10 });
    EXPECT_THROW(host->layout({}, { 20, 20 }), AException);
}

TEST(DeclarativeLayoutTest, AProbeCannotReplaceTheActivePlacementPlan) {
    auto x = _new<AProperty<int>>(0);
    auto child = _new<AView>();
    auto host = Layout {
        .measure = [x](const MeasureScope& scope) {
            const auto [box] = scope.measure<1>();
            const auto y = scope.constraints.isInlineTight() ? 3 : 7;
            return scope.layout({ 100, 20 }, [=](const auto& place) { place(box, { **x, y }); });
        },
    } += {
        child,
    };
    host->layout({}, { 100, 20 });
    EXPECT_EQ(host->measure({}), glm::ivec2(100, 20));
    *x = 5;
    host->layout({}, { 100, 20 });
    EXPECT_EQ(child->getPosition(), glm::ivec2(5, 3));
}

TEST(DeclarativeLayoutTest, AGeometrySignalCanRetargetMeasurementDuringPlacement) {
    auto gap = _new<AProperty<int>>(5);
    auto first = _new<AView>();
    auto second = _new<AView>();
    auto host = Layout {
        .measure = [gap](const MeasureScope& scope) {
            const auto [a, b] = scope.measure<2>();
            const auto offset = **gap;
            return scope.layout({ 80, 20 }, [=](const auto& place) {
                place(a, { 1, 0 });
                place(b, { offset, 0 });
            });
        },
    } += {
        first,
        second,
    };
    AObject::connect(first->geometryChanged, gap, [gap] { *gap = 12; });
    host->layout({}, { 80, 20 });
    EXPECT_EQ(second->getPosition().x, 5);
    AThread::processMessages();
    host->layout({}, { 80, 20 });
    EXPECT_EQ(second->getPosition().x, 12);
}

TEST(DeclarativeLayoutTest, OmittedChildCanReturnAtTheSameCoordinates) {
    auto show = _new<AProperty<bool>>(true);
    auto child = _new<AView>();
    child->setFixedSize({ 20, 10 });
    auto host = Layout {
        .measure = [show](const MeasureScope& scope) {
            const auto [box] = scope.measure<1>();
            return scope.layout(box.size(), [=](const auto& place) {
                if (**show) {
                    place(box);
                }
            });
        },
    } += {
        child,
    };
    auto outer = Stacked {} += {
        host,
    };
    outer->layout({}, { 20, 10 });
    EXPECT_TRUE(outer->consumesClick({ 5, 5 }));
    *show = false;
    outer->layout({}, { 20, 10 });
    EXPECT_FALSE(outer->consumesClick({ 5, 5 }));
    EXPECT_EQ(host->getViewAt({ 5, 5 }), nullptr);
    *show = true;
    outer->layout({}, { 20, 10 });
    EXPECT_TRUE(outer->consumesClick({ 5, 5 }));
    EXPECT_EQ(host->getViewAt({ 5, 5 }), child);
}

TEST(DeclarativeLayoutTest, BackgroundChangesInvalidateAncestorHitTests) {
    auto inner = Stacked {} += {};
    inner->setFixedSize({ 30, 30 });
    auto outer = Stacked {} += {
        inner,
    };
    outer->layout({}, { 30, 30 });
    EXPECT_FALSE(outer->consumesClick({ 5, 5 }));
    inner->setModifier(ass::SolidFill { AColor::WHITE });
    EXPECT_TRUE(outer->consumesClick({ 5, 5 }));
    inner->setModifier({});
    EXPECT_FALSE(outer->consumesClick({ 5, 5 }));
}

TEST(DeclarativeLayoutTest, MeasureCannotInvalidateItsOwnChildren) {
    _<AViewContainer> host;
    bool mutate = true;
    host = Layout {
        .measure = [&](const MeasureScope& scope) {
            if (mutate) {
                host->addView(_new<AView>());
            }
            return scope.layout({ 10, 10 }, [](const auto&) {});
        },
    } += {};
    EXPECT_THROW((void)host->measure({}), AException);
    EXPECT_THROW((void)host->computeMinMaxAxis(-1), AException);
    EXPECT_TRUE(host->getViews().empty());
    mutate = false;
    host->addView(_new<AView>());
    EXPECT_EQ(host->measure({}), glm::ivec2(10, 10));
    EXPECT_EQ(host->computeMinMaxAxis(-1).min, 10);
}
}   // namespace
