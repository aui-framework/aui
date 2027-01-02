// SPDX-License-Identifier: MPL-2.0
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/Layout/AHorizontalLayout.h>
#include <AUI/Layout/AVerticalLayout.h>
#include <AUI/View/AViewContainer.h>
#include <AUI/ASS/Property/Enabled.h>
#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Margin.h>
#include <AUI/ASS/Property/MaxSize.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/Opacity.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/Visibility.h>
#include <AUI/View/AView.h>
#include <gtest/gtest.h>
#include <AUI/Util/Declarative/Modifiers.h>

namespace {
using namespace ass;

TEST(ModifierReplacementTest, RemovingAChainRestoresEachViewsOwnValues) {
    auto first = _new<AView>();
    auto second = _new<AView>();
    first->setPadding({ .left = 7 });
    first->setOpacity(0.75f);
    second->setDisabled();
    const auto hidden = Modifier {} | Enabled { false } | Visibility::GONE | Padding { 16_px } | Opacity { 0.2f };
    for (const auto& view : { first, second }) {
        view->setModifier(hidden);
        EXPECT_FALSE(view->enabled());
        EXPECT_EQ(view->getVisibility(), Visibility::GONE);
        EXPECT_EQ(view->getPadding().left, 16);
        view->setModifier({});
        EXPECT_EQ(view->getVisibility(), Visibility::VISIBLE);
    }
    EXPECT_TRUE(first->enabled());
    EXPECT_FALSE(second->enabled());
    EXPECT_EQ(first->getPadding().left, 7);
    EXPECT_EQ(second->getPadding().left, 0);
    EXPECT_FLOAT_EQ(first->getOpacity(), 0.75f);
    EXPECT_FLOAT_EQ(second->getOpacity(), 1.f);
}

TEST(ModifierReplacementTest, APartialChainReleasesIndividualAxesAndEdges) {
    auto view = _new<AView>();
    view->setFixedSize({ 21, 22 });
    view->setMinSize({ 1, 2 });
    view->setMaxSize({ 71, 72 });
    view->setMargin({ .left = 4 });
    const auto sizes = Modifier {} | FixedSize { 30_px } | MinSize { 5_px } | MaxSize { 50_px };
    view->setModifier(Modifier {} | Margin { 9_px } | sizes);
    view->setModifier(Modifier {} | FixedSize { {}, 31_px } | MinSize { 6_px, {} } | MaxSize { {}, 51_px } |
                      Margin { 3_px, {}, {}, {} });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(21, 31));
    EXPECT_EQ(view->getMinSize(), glm::ivec2(6, 2));
    EXPECT_EQ(view->getMaxSize(), glm::ivec2(71, 51));
    EXPECT_EQ(view->getMargin().left, 4);
    EXPECT_EQ(view->getMargin().top, 3);
    view->setModifier({});
    EXPECT_EQ(view->getMinSize(), glm::ivec2(1, 2));
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(21, 22));
}

TEST(ModifierReplacementTest, ReplacingFromAnElementKeepsTheNewChain) {
    auto view = _new<AView>();
    Modifier outer;
    outer.then([](AView& target) { target.setModifier(Padding { 8_px }); });
    view->setModifier(outer | Padding { 16_px });
    EXPECT_EQ(view->getPadding().left, 8);
}

TEST(ModifierReplacementTest, ReactiveMiddlePreservesOrderAndReleasesUnspecifiedAxes) {
    auto wide = _new<AProperty<bool>>(true);
    auto view = _new<AView>();
    view->setFixedSize({ 21, 22 });
    auto size = Modifier {} | AUI_REACT(**wide ? FixedSize { 80_px, {} } : FixedSize { {}, 50_px });
    view->setModifier(Modifier {} | Padding { 1_px } | size | Margin { 2_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(82, 22));
    *wide = false;
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(21, 52));
    EXPECT_EQ(view->getPadding().left, 1);
    EXPECT_EQ(view->getMargin().left, 2);

    view->setModifier(size | FixedSize { 40_px, {} });
    *wide = true;
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(80, 22));
    view->setModifier({});
    *wide = false;
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(21, 22));
}

TEST(ModifierReplacementTest, PaddingAndSizeRunFromOutsideIn) {
    auto view = _new<AView>();
    const auto size = Modifier {} | aui::Size { 40_px, 60_px };
    const auto frame = Modifier {} | aui::Padding { 6_px, 4_px };
    view->setModifier(frame | size | aui::Padding { 2_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(48, 72));
    EXPECT_EQ(view->getPadding().leftTop(), glm::ivec2(6, 8));
    view->setModifier(size | frame | aui::Size { 10_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(40, 60));
    EXPECT_EQ(view->getPadding().leftTop(), glm::ivec2(4, 6));
    view->setModifier(Modifier {} | aui::Height { 10_px } | aui::Padding { 2_px } | aui::Width { 20_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(24, 10));
    view->setModifier(Modifier {} | aui::Padding { 2_px, 3_px, 4_px, 1_px } | aui::Size { 10_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(14, 16));
    EXPECT_EQ(view->getPadding().leftTop(), glm::ivec2(1, 2));
    view->setModifier({});
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(0));
    EXPECT_EQ(view->getPadding(), ABoxFields {});
}

TEST(ModifierReplacementTest, OuterConstraintsLimitInnerSizePerAxis) {
    auto view = _new<AView>();
    const auto range = Modifier {} | MinSize { 30_px, {} } | MaxSize { {}, 60_px };
    view->setModifier(range | aui::Padding { 4_px } | aui::Size { 10_px, 100_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(30, 60));
    view->setModifier(Modifier {} | aui::Padding { 4_px } | range | aui::Size { 10_px, 100_px });
    EXPECT_EQ(view->getFixedSize(), glm::ivec2(38, 68));
    view->setModifier(Modifier {} | aui::Size { 10_px, 100_px } | range);
    view->layout({}, { 200, 200 });
    EXPECT_EQ(view->getSize(), glm::ivec2(10, 100));
}

TEST(ModifierReplacementTest, SharedExpressionsKeepEachViewsOwnDefaults) {
    auto show = _new<AProperty<bool>>(true);
    auto alpha = _new<AProperty<float>>(0.3f);
    auto first = _new<AView>();
    auto second = _new<AView>();
    first->setPadding({ .left = 7 });
    second->setPadding({ .left = 5 });
    first->setOpacity(0.75f);
    ASSERT_FLOAT_EQ(first->getOpacity(), 0.75f);
    auto padding = Modifier {} | AUI_REACT(**show ? Padding { 4_px } : Padding { 9_px, {}, {}, {} });
    const auto style = padding | AUI_REACT(Opacity { **alpha });
    first->setModifier(style);
    second->setModifier(style);
    *show = false;
    EXPECT_EQ(first->getPadding().left, 7);
    EXPECT_EQ(second->getPadding().left, 5);
    EXPECT_EQ(first->getPadding().top, 9);
    first->setModifier({});
    *alpha = 0.6f;
    *show = true;
    EXPECT_FLOAT_EQ(first->getOpacity(), 0.75f);
    EXPECT_FLOAT_EQ(second->getOpacity(), 0.6f);
    EXPECT_EQ(first->getPadding().left, 7);
    EXPECT_EQ(second->getPadding().left, 4);
    second->setModifier({});
    EXPECT_FLOAT_EQ(second->getOpacity(), 1.f);
    EXPECT_EQ(second->getPadding().left, 5);
}

TEST(ModifierReplacementTest, ReactiveElementCanRemoveItselfDuringDelivery) {
    auto alpha = _new<AProperty<float>>(1.f);
    auto view = _new<AView>();
    auto style = Modifier {} | AUI_REACT(Opacity { **alpha });
    style.then([](AView& target) {
        if (target.getOpacity() < 0.5f) {
            target.setModifier(Padding { 8_px });
        }
    });
    view->setModifier(std::move(style));
    *alpha = 0.25f;
    EXPECT_FLOAT_EQ(view->getOpacity(), 1.f);
    EXPECT_EQ(view->getPadding().left, 8);
    *alpha = 0.75f;
    EXPECT_FLOAT_EQ(view->getOpacity(), 1.f);
}

}   // namespace

TEST(ModifierReplacementTest, ExtendingATemporaryDoesNotCopyPreviousElements) {
    struct CountCopies {
        int& count;
        explicit CountCopies(int& count) : count(count) {}
        CountCopies(const CountCopies& other) : count(other.count) { ++count; }
        CountCopies(CountCopies&&) = default;
        void operator()(AView&) const {}
    };

    int copies = 0;
    Modifier prefix;
    prefix.then(CountCopies(copies));
    copies = 0;
    auto chain = std::move(prefix) | Padding { 1_px } | Margin { 2_px } | Opacity { 0.5f };
    EXPECT_EQ(copies, 0);
    // Extending a retained prefix must still detach the new chain from its sibling.
    auto sibling = chain | Padding { 3_px };
    auto view = _new<AView>();
    view->setModifier(chain);
    EXPECT_EQ(view->getPadding().left, 1);
    view->setModifier(sibling);
    EXPECT_EQ(view->getPadding().left, 4);
}

TEST(ModifierReplacementTest, SpacingRestoresIntrinsicSizeAndChildGeometry) {
    auto host = _new<AViewContainer>();
    host->setLayout(std::make_unique<AVerticalLayout>(3));
    auto first = _new<AView>();
    auto second = _new<AView>();
    first->setFixedSize({ 20, 10 });
    second->setFixedSize({ 20, 10 });
    host->setViews({ first, second });
    auto checkGap = [&](int expected) {
        EXPECT_EQ(host->measure({}).y, 20 + expected);
        host->layout({}, { 20, 60 });
        EXPECT_EQ(second->getPosition().y - first->getPosition().y, 10 + expected);
    };
    checkGap(3);
    host->setModifier(ass::LayoutSpacing { 9_px });
    checkGap(9);
    host->setModifier(ass::LayoutSpacing { 1_px });
    checkGap(1);
    host->setModifier({});
    checkGap(3);
}

TEST(ModifierReplacementTest, NewLayoutKeepsItsOwnOriginalSpacing) {
    auto host = _new<AViewContainer>();
    host->setLayout(std::make_unique<AVerticalLayout>(3));
    host->ensureAssUpdated();
    host->setModifier(ass::LayoutSpacing { 12_px });
    auto replacement = std::make_unique<AHorizontalLayout>(7);
    auto& row = *replacement;
    host->setLayout(std::move(replacement));
    host->ensureAssUpdated();
    EXPECT_EQ(row.getSpacing(), 12);
    host->setModifier({});
    EXPECT_EQ(row.getSpacing(), 7);
}
