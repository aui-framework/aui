// SPDX-License-Identifier: MPL-2.0
#include <AUI/Util/Declarative/CompositionLocal.h>
#include <AUI/View/AForEachUI.h>
#include <gtest/gtest.h>
#include <thread>

namespace {
const aui::CompositionLocal<_<AProperty<AString>>> localTitle { _new<AProperty<AString>>("Default") };

struct Heading {
    aui::contract::In<aui::Modifier> modifier;

    static _<ALabel> render(Heading p) {
        auto title = localTitle.current();
        return aui::makeView(aui::Label {
            .modifier = std::move(p.modifier),
            .text = AUI_REACT(**title),
        });
    }
};
}   // namespace

TEST(CompositionLocal, NestedProvidersAreIndependentByKey) {
    static constexpr aui::CompositionLocal<int> first { 1 };
    static constexpr aui::CompositionLocal<int> second { 2 };
    EXPECT_EQ(first.current(), 1);
    auto result = first.provide(3, [&] {
        EXPECT_EQ(second.current(), 2);
        second.provide(4, [&] {
            EXPECT_EQ(first.current(), 3);
            first.provide(5, [&] {
                EXPECT_EQ(first.current(), 5);
                EXPECT_EQ(second.current(), 4);
            });
            EXPECT_EQ(first.current(), 3);
        });
        EXPECT_EQ(second.current(), 2);
        return first.current();
    });
    EXPECT_EQ(result, 3);
    EXPECT_EQ(first.current(), 1);
}

TEST(CompositionLocal, RestoresOuterAndDefaultValuesAfterExceptions) {
    const aui::CompositionLocal<int> local { 1 };
    struct Failure {};
    auto fail = [&] {
        local.provide(2, [&] {
            EXPECT_THROW(local.provide(3, [] { throw Failure {}; }), Failure);
            EXPECT_EQ(local.current(), 2);
            throw Failure {};
        });
    };
    EXPECT_THROW(fail(), Failure);
    EXPECT_EQ(local.current(), 1);
}

#if !AUI_PLATFORM_EMSCRIPTEN
TEST(CompositionLocal, CurrentThreadOnly) {
    const aui::CompositionLocal<int> local { 1 };
    local.provide(2, [&] {
        std::thread worker([&] {
            EXPECT_EQ(local.current(), 1);
            local.provide(3, [&] { EXPECT_EQ(local.current(), 3); });
            EXPECT_EQ(local.current(), 1);
        });
        worker.join();
        EXPECT_EQ(local.current(), 2);
    });
}
#endif

TEST(CompositionLocal, BuildsReturnedComponentBeforeRestoringAndKeepsCapturedStateReactive) {
    auto title = _new<AProperty<AString>>("First");
    auto label = localTitle.provide(title, [] { return Heading {}; });
    static_assert(std::same_as<decltype(label), _<ALabel>>);
    EXPECT_EQ(**localTitle.current(), "Default");
    EXPECT_EQ(*label->text(), "First");
    *title = "Second";
    EXPECT_EQ(*label->text(), "Second");
}

TEST(CompositionLocal, DeferredRowsCanProvideTheirCapturedValue) {
    auto title = _new<AProperty<AString>>("Row");
    auto rows = localTitle.provide(title, [] {
        auto captured = localTitle.current();
        const AVector<int> items = { 1, 2 };
        return aui::Vertical {} += AUI_FOR(item, items) {
            return localTitle.provide(captured, [] { return Heading {}; });
        };
    });
    EXPECT_EQ(**localTitle.current(), "Default");
    rows->layout({ 0, 0 }, { 100, 100 });
    ASSERT_EQ(rows->getViews().size(), 2u);
    for (const auto& row : rows->getViews()) {
        auto label = _cast<ALabel>(row);
        ASSERT_TRUE(label);
        EXPECT_EQ(*label->text(), "Row");
    }
}
