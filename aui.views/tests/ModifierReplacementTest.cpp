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
    EXPECT_EQ(view->getPadding().left, 3);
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
