// SPDX-License-Identifier: MPL-2.0
#include <AUI/Util/Declarative/CompositionLocal.h>
#include <AUI/View/AForEachUI.h>
#include <gtest/gtest.h>
#include <thread>

namespace {
template <class T>
concept CanBorrowInput = requires(T&& input) { std::forward<T>(input).operator->(); };

using Title = aui::contract::In<AString>;
static_assert(CanBorrowInput<const Title&> && !CanBorrowInput<Title> && !CanBorrowInput<const Title>);
static_assert(std::same_as<decltype(std::declval<const Title&>().value()), const AString&>);
static_assert(std::same_as<decltype(std::declval<Title>().value()), AString>);
static_assert(std::same_as<decltype(*std::declval<const Title>()), AString>);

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

TEST(ContractIn, TemporaryReturnsOwnedConstantAndReactiveValues) {
    const auto& constant = Title { AString("Example") }.value();
    auto title = _new<AProperty<AString>>("Initial");
    const auto& snapshot = *Title { AUI_REACT(**title) };
    *title = "Changed";
    EXPECT_EQ(constant, "Example");
    EXPECT_EQ(snapshot, "Initial");
}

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

TEST(CompositionLocal, ExistingChildrenFollowTheNearestProviderAcrossReparenting) {
    using namespace aui;
    static constexpr CompositionLocal<int> density { 1 };
    static constexpr CompositionLocal<int> unrelated { 2 };
    auto leaf = makeView(View {});
    auto current = density.provide(3, [&] { return density.bind(*leaf); });
    auto row = Row {} += { leaf, };
    auto outer = Column {} += { row, };
    EXPECT_EQ(**current, 3);
    density.provide(*outer, 4);
    EXPECT_EQ(**current, 4);
    unrelated.provide(*row, 5);
    EXPECT_EQ(**current, 4);
    density.provide(*row, 6);
    density.provide(*outer, 7);
    EXPECT_EQ(**current, 6);
    outer->addView(leaf);
    EXPECT_EQ(**current, 7);
    outer->removeView(leaf);
    EXPECT_EQ(**current, 3);
    row->addView(leaf);
    EXPECT_EQ(**current, 6);
}

TEST(CompositionLocal, TransferringChildrenWithoutALayoutUsesTheNewParent) {
    static constexpr aui::CompositionLocal<int> density { 1 };
    auto from = _new<AViewContainer>();
    auto to = _new<AViewContainer>();
    auto child = _new<AView>();
    auto current = density.bind(*child);
    density.provide(*from, 2);
    density.provide(*to, 3);
    from->addView(child);
    EXPECT_EQ(**current, 2);
    to->setContents(from);
    EXPECT_EQ(**current, 3);
}

TEST(CompositionLocal, DisabledChildrenFollowProviderUpdatesAndReparenting) {
    static constexpr aui::CompositionLocal<int> density { 1 };
    auto from = _new<AViewContainer>();
    auto to = _new<AViewContainer>();
    auto child = _new<AView>();
    const auto current = density.bind(*child);
    child->setEnabled(false);
    from->addView(child);
    density.provide(*from, 2);
    EXPECT_EQ(**current, 2);
    density.provide(*to, 3);
    to->addView(child);
    EXPECT_EQ(**current, 3);
    to->removeView(child);
    EXPECT_EQ(**current, 1);
}

TEST(CompositionLocal, RetainedSubtreeFallsBackWhenItsProviderIsDestroyed) {
    static constexpr aui::CompositionLocal<int> density { 1 };
    auto root = _new<AViewContainer>();
    auto row = _new<AViewContainer>();
    auto child = _new<AView>();
    const auto current = density.bind(*child);
    row->addView(child);
    density.provide(*root, 2);
    root->addView(row);
    EXPECT_EQ(**current, 2);
    root.reset();
    EXPECT_EQ(row->getParent(), nullptr);
    EXPECT_EQ(**current, 1);
}

TEST(CompositionLocal, ViewBindingReleasesPreviousProviderAndConsumer) {
    using namespace aui;
    _weak<ALabel> child;
    _weak<AProperty<AString>> old;
    {
        auto label = makeView(Label { .text = "Title" });
        child = label;
        auto title = localTitle.bind(*label);
        auto root = Row {} += { label, };
        localTitle.provide(*root, _new<AProperty<AString>>("Before"));
        old = **title;
        EXPECT_FALSE(old.expired());
        localTitle.provide(*root, _new<AProperty<AString>>("After"));
        EXPECT_TRUE(old.expired());
        EXPECT_EQ(****title, "After");
    }
    EXPECT_TRUE(child.expired());
}

TEST(CompositionLocal, DroppingBindingDisconnectsWhileViewRemainsAlive) {
    static constexpr aui::CompositionLocal<int> density { 1 };
    auto view = _new<AView>();
    _weak<AProperty<int>> released;
    {
        auto value = density.bind(*view);
        released = value;
        density.provide(*view, 2);
        EXPECT_EQ(**value, 2);
    }
    EXPECT_TRUE(released.expired());
    density.provide(*view, 3);
    EXPECT_EQ(density.current(*view), 3);
}

TEST(CompositionLocal, DirectReadTracksReparentingAndReleasesUnusedDependencies) {
    static constexpr aui::CompositionLocal<int> density { 1 };
    auto parent = _new<AViewContainer>();
    auto child = _new<AView>();
    density.provide(*parent, 3);
    auto active = _new<AProperty<bool>>(true);
    auto reads = _new<int>(0);
    APropertyPrecomputed<int> value(AUI_REACT((++*reads, **active ? density.current(*child) : 0)));
    EXPECT_EQ(*value, 1);
    parent->addView(child);
    EXPECT_EQ(*value, 3);
    density.provide(*parent, 4);
    EXPECT_EQ(*value, 4);
    *active = false;
    EXPECT_EQ(*value, 0);
    const auto previous = *reads;
    density.provide(*parent, 5);
    EXPECT_EQ(*reads, previous);
    *active = true;
    EXPECT_EQ(*value, 5);
}
