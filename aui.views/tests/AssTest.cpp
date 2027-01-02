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

#include <gmock/gmock.h>
#include <AUI/ASS/ASS.h>
#include <AUI/ASS/AAssHelper.h>
#include <AUI/View/AView.h>
#include <AUI/View/AViewContainer.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/AStylesheet.h>

using namespace ass;

TEST(AssTest, Merge1) {
    BackgroundImage rule1{ "icon.svg" };
    BackgroundImage rule2{ {}, AColor::RED };

    rule1 = rule2;
    EXPECT_EQ(std::get<AString>(*rule1.image), "icon.svg");
    EXPECT_EQ(*rule1.overlayColor, AColor::RED);
}

TEST(AssTest, ReplacingTheBackgroundClearsThePreviousImageAndCropping) {
    auto view = _new<AView>();
    view->setCustomStyle({ BackgroundImage { "first.svg" }, BackgroundCropping::H4_1 });
    view->ensureAssUpdated();
    const auto& helper = view->getAssHelper();
    ASSERT_TRUE(helper->background().source.image);
    ASSERT_TRUE(helper->background().cropping.size);

    view->setCustomStyle({ BackgroundImage { {}, AColor::RED } });
    EXPECT_FALSE(helper->background().source.image);
    EXPECT_FALSE(helper->background().cropping.size);
    EXPECT_EQ(*helper->background().source.overlayColor, AColor::RED);
    view->setCustomStyle({});
    EXPECT_TRUE(view->getCustomAss().declarations().empty());
    EXPECT_FALSE(helper);
}

TEST(AssTest, PlainModifierDoesNotAllocateStylesheetState) {
    auto parent = _new<AViewContainer>();
    auto child = _new<AView>();
    parent->addView(child);
    parent->setModifier(Modifier {} | Padding { 3_px });
    child->setModifier(Modifier {} | Padding { 4_px } | SolidFill { AColor::RED });
    parent->ensureAssUpdated();
    child->ensureAssUpdated();
    EXPECT_FALSE(parent->getAssHelper());
    EXPECT_FALSE(child->getAssHelper());
    EXPECT_FALSE(child->customCssPropertyChanged);
    EXPECT_EQ(child->getPadding().left, 4);

    child->setCustomStyle({ MinSize { 23_px } });
    ASSERT_TRUE(child->getAssHelper());
    EXPECT_EQ(child->getMinSize(), glm::ivec2(23));
    child->setCustomStyle({});
    EXPECT_FALSE(child->getAssHelper());
    EXPECT_EQ(child->getMinSize(), glm::ivec2(0));
    EXPECT_EQ(child->getPadding().left, 4);
}

TEST(AssTest, ReparentingReevaluatesTheStylesheetAndReleasesItsConnections) {
    auto styled = _new<AViewContainer>();
    styled->setExtraStylesheet(AStylesheet { { c(".item"), MinSize { 19_px } } });
    auto plain = _new<AViewContainer>();
    auto child = _new<AView>();
    child->addAssName(".item");
    styled->addView(child);
    child->ensureAssUpdated();
    ASSERT_TRUE(child->getAssHelper());
    EXPECT_EQ(child->getMinSize(), glm::ivec2(19));

    styled->removeView(child);
    plain->addView(child);
    child->ensureAssUpdated();
    EXPECT_FALSE(child->getAssHelper());
    EXPECT_FALSE(child->customCssPropertyChanged);
    EXPECT_EQ(child->getMinSize(), glm::ivec2(0));

    plain->removeView(child);
    styled->addView(child);
    child->ensureAssUpdated();
    EXPECT_EQ(child->getMinSize(), glm::ivec2(19));
}

TEST(AssTest, ReplacingConditionalStylesRebindsOnlyCurrentSelectors) {
    auto view = _new<AView>();
    view->ensureAssUpdated();
    ASSERT_FALSE(view->getAssHelper());
    view->setCustomStyle({ on_state::Focused { MinSize { 9_px } } });
    view->onFocusAcquired();
    EXPECT_EQ(view->getMinSize(), glm::ivec2(9));
    view->setCustomStyle({ on_state::Disabled { MinSize { 5_px } } });
    EXPECT_EQ(view->getMinSize(), glm::ivec2(0));
    view->onFocusLost();
    view->setEnabled(false);
    EXPECT_EQ(view->getMinSize(), glm::ivec2(5));
    view->setCustomStyle({});
    EXPECT_FALSE(view->getAssHelper());
    EXPECT_EQ(view->getMinSize(), glm::ivec2(0));
}
