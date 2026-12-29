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
#include <AUI/Model/ATreeModel.h>
#include <AUI/View/ATreeView.h>
#include "ScrollAreaTestHelper.h"

namespace {

class FixedWidthTreeItemView : public AView {
public:
    FixedWidthTreeItemView(int width, int height) : mWidth(width), mHeight(height) {}

    glm::ivec2 onIntrinsicMeasure(AConstraints) override {
        return { mWidth, mHeight };
    }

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

_<AScrollbar> verticalScrollbar(ATreeView& treeView) {
    return scrollbar(_cast<AViewContainer>(treeView.getViews().at(0)), ALayoutDirection::VERTICAL);
}

_<AScrollbar> horizontalScrollbar(ATreeView& treeView) {
    return scrollbar(_cast<AViewContainer>(treeView.getViews().at(0)), ALayoutDirection::HORIZONTAL);
}

}   // namespace

TEST(ATreeView, ShowsHorizontalScrollbarForWideRows) {
    auto model = _new<ATreeModel<AString>>(AVector<ATreeModel<AString>::Item> {
        { .value = "row" },
    });

    ATreeView treeView;
    treeView.setViewFactory([](const _<ITreeModel<AString>>&, const ATreeModelIndex&) {
        return _new<FixedWidthTreeItemView>(150, 20);
    });
    treeView.setModel(model);

    // the rows are 25px tall in total, so this height leaves room for the horizontal scrollbar; see
    // ShowsBothScrollbarsWhenHorizontalScrollbarEatsRemainingHeight for the tight case.
    treeView.layout({ 0, 0 }, { 100, 80 });

    EXPECT_TRUE(static_cast<bool>(horizontalScrollbar(treeView)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    EXPECT_FALSE(static_cast<bool>(verticalScrollbar(treeView)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));

    // the scrollbar's margin box occupies the bottom of the content box and spans its whole width.
    const auto scrollbar = horizontalScrollbar(treeView);
    const auto margin = scrollbar->getMargin();
    EXPECT_EQ(
        scrollbar->getPosition().y,
        treeView.getHeight() - treeView.getPadding().bottom - scrollbar->getHeight() - margin.bottom);
    EXPECT_EQ(
        scrollbar->getWidth() + margin.horizontal() + treeView.getPadding().horizontal(), treeView.getWidth());
}

TEST(ATreeView, ShowsBothScrollbarsWhenHorizontalScrollbarEatsRemainingHeight) {
    auto model = _new<ATreeModel<AString>>(AVector<ATreeModel<AString>::Item> {
        { .value = "row" },
    });

    ATreeView treeView;
    treeView.setViewFactory([](const _<ITreeModel<AString>>&, const ATreeModelIndex&) {
        return _new<FixedWidthTreeItemView>(150, 20);
    });
    treeView.setModel(model);

    // the single 25px tall row fits in 40px, but not in what's left of it once the horizontal scrollbar is there.
    // overflow: auto behaves the same way: one scrollbar may bring up the other one.
    treeView.layout({ 0, 0 }, { 100, 40 });

    EXPECT_TRUE(static_cast<bool>(horizontalScrollbar(treeView)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
    EXPECT_TRUE(static_cast<bool>(verticalScrollbar(treeView)->getVisibility() & Visibility::FLAG_RENDER_NEEDED));
}

TEST(ATreeView, SelectScrollsHorizontallyToRevealWideRows) {
    auto model = _new<ATreeModel<AString>>(AVector<ATreeModel<AString>::Item> {
        { .value = "row" },
    });

    ATreeView treeView;
    treeView.setViewFactory([](const _<ITreeModel<AString>>&, const ATreeModelIndex&) {
        return _new<FixedWidthTreeItemView>(150, 20);
    });
    treeView.setModel(model);
    treeView.layout({ 0, 0 }, { 100, 40 });

    treeView.select(model->indexOfChild(0, 0, ATreeModelIndex::ROOT));

    EXPECT_GT(horizontalScrollbar(treeView)->getCurrentScroll(), 0);
}
