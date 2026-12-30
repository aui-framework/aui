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
#include <AUI/Layout/HVLayout.h>
#include <AUI/Layout/AHorizontalLayout.h>
#include <AUI/Layout/AVerticalLayout.h>
#include <AUI/View/AGroupBox.h>
#include <AUI/View/AView.h>
#include <AUI/View/AViewContainer.h>

namespace {

using VerticalHVLayout = aui::HVLayout<ALayoutDirection::VERTICAL>;

class FixedMeasureView : public AView {
public:
    FixedMeasureView(int width, int height) : mWidth(width), mHeight(height) {}

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = mWidth,
            .max = mWidth,
        };
    }

private:
    int mWidth;
    int mHeight;
};

class PreferredButMinConstrainedView : public AView {
public:
    PreferredButMinConstrainedView(int preferredWidth, int preferredHeight, glm::ivec2 minSize)
        : mPreferredWidth(preferredWidth), mPreferredHeight(preferredHeight) {
      setCustomStyle({
        ass::MinSize { AMetric(minSize.x, AMetric::T_PX), AMetric(minSize.y, AMetric::T_PX) }
      });
    }

    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        return {
            constraints.isInlineTight() ? constraints.maxInline : mPreferredWidth,
            constraints.isBlockTight() ? constraints.maxBlock : mPreferredHeight,
        };
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        return {
            .min = mPreferredWidth,
            .max = mPreferredWidth,
        };
    }

private:
    int mPreferredWidth;
    int mPreferredHeight;
};

} // namespace

// A container never hands out more space than it has, so the styled minimum of the contents yields to a narrower
// parent instead of overflowing it.
TEST(AGroupBox, StyledMinimumWidthOfContentYieldsToNarrowerParent) {
    auto groupBox = aui::GroupBox { .title = _new<FixedMeasureView>(20, 10) } += {
        _new<PreferredButMinConstrainedView>(120, 20, glm::ivec2(60, 0)),
    };

    auto parent = _new<AViewContainer>();
    parent->setLayout(std::make_unique<AVerticalLayout>());
    parent->addView(groupBox);

    parent->layout(0, 0, 60, 100);

    EXPECT_EQ(groupBox->getWidth(), 60);
}

TEST(AGroupBox, StyledMinimumWidthYieldsToNarrowerExpandingParentLayout) {
    auto groupBox = aui::GroupBox { .title = _new<FixedMeasureView>(20, 10) } += {
        _new<PreferredButMinConstrainedView>(120, 20, glm::ivec2(60, 0)),
    };
    groupBox->setExpanding({ 1, 0 });

    auto parent = _new<AViewContainer>();
    parent->setLayout(std::make_unique<AHorizontalLayout>());
    parent->addView(groupBox);

    parent->layout(0, 0, 40, 100);

    EXPECT_EQ(groupBox->getWidth(), 40);
}


TEST(AGroupBox, CheckBoxTitleControlsBody) {
    /// [checkBoxTitle]
    auto enabled = _new<AProperty<bool>>(false);
    auto title = aui::CheckBox {
        .checked = AUI_REACT(**enabled),
        .onCheckedChange = [enabled](bool value) { *enabled = value; },
    } += {
        aui::Label { .text = "Notifications" },
    };
    auto group = aui::GroupBox { .title = title } += {
        aui::Label { .text = "Email" },
        aui::Label { .text = "Messages" },
    };
    /// [checkBoxTitle]
    ASSERT_EQ(group->getViews().size(), 2);
    auto frame = group->getViews().back();
    EXPECT_FALSE(*frame->enabled());
    EXPECT_TRUE(*title->enabled());
    title->click();
    EXPECT_TRUE(*frame->enabled());
    *enabled = false;
    EXPECT_FALSE(*frame->enabled());
    EXPECT_TRUE(*title->enabled());
}

TEST(AGroupBox, BareCheckBoxAndEmptyTitle) {
    auto title = _new<ACheckBox::Box>();
    title->checked = true;
    auto child = _new<AView>();
    auto group = aui::GroupBox { .title = title } += {
        child,
    };
    EXPECT_TRUE(*child->enabled());
    title->checked = false;
    EXPECT_FALSE(*child->enabled());
    EXPECT_TRUE(*title->enabled());
    auto empty = aui::makeView(aui::GroupBox {});
    EXPECT_TRUE(empty->getAssNames().contains(".agroupbox"));
    EXPECT_TRUE(empty->getViews().front()->getAssNames().contains(".agroupbox-title"));
}
