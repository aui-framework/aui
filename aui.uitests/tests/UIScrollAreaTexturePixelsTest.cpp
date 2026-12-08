/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <gtest/gtest.h>
#include <typeinfo>
#include "AUI/ASS/Property/BackgroundSolid.h"
#include "AUI/ASS/Property/FixedSize.h"
#include "AUI/Image/AImage.h"
#include "AUI/Platform/ARenderingContextOptions.h"
#include "AUI/Platform/AWindow.h"
#include "AUI/Platform/IRenderingContext.h"
#include "AUI/Util/UIBuildingHelpers.h"
#include "AUI/View/AScrollArea.h"

using namespace declarative;

namespace {
constexpr int CELL = 20;
constexpr int ROWS = 40;
constexpr int COLUMNS = 30;
constexpr int VIEWPORT = 200;

struct Renderer {
    const char* name;
    ARenderingContextOptions::InitializationVariant options;
};

std::ostream& operator<<(std::ostream& os, const Renderer& r) { return os << r.name; }

AColor cellColor(int row, int column) {
    return AColor(float(row % 7) / 6.f, float(column % 5) / 4.f, float((row + column) % 3) / 2.f);
}
}   // namespace

/**
 * The viewport of a scroll area is rendered to a texture; scrolling moves the pixels already in it and renders only the
 * strips that came into view. The result must be the same as rendering the viewport from scratch.
 *
 * Opens a real window on the user's desktop, so it's opt-in: set AUI_TEST_REAL_WINDOWS=1.
 */
class UIScrollAreaTexturePixelsTest : public testing::TestWithParam<Renderer> {
protected:
    void SetUp() override {
        if (!std::getenv("AUI_TEST_REAL_WINDOWS")) {
            GTEST_SKIP() << "Opens a real window; set AUI_TEST_REAL_WINDOWS=1 to run";
        }
        mPreviousOptions = ARenderingContextOptions::get();
        ARenderingContextOptions::set({
          .initializationOrder { GetParam().options },
          .flags = ARenderContextFlags::NO_SMOOTH | ARenderContextFlags::NO_VSYNC,
        });

        auto grid = _new<AViewContainer>();
        grid->setLayout(std::make_unique<AVerticalLayout>());
        for (int row = 0; row < ROWS; ++row) {
            auto line = _new<AViewContainer>();
            line->setLayout(std::make_unique<AHorizontalLayout>());
            for (int column = 0; column < COLUMNS; ++column) {
                line->addView(_new<AView>() AUI_OVERRIDE_STYLE {
                    ass::FixedSize { AMetric(CELL, AMetric::T_PX) },
                    ass::BackgroundSolid { cellColor(row, column) },
                });
            }
            grid->addView(line);
        }

        try {
            AWindow::setWindowManager<AWindowManager>();
            mWindow = _new<AWindow>("Scroll texture", 320_px, 320_px);
            mWindow->setContents(Centered {
              mScroll = AScrollArea::Builder().withContents(grid).build() AUI_OVERRIDE_STYLE {
                ass::FixedSize(AMetric(VIEWPORT, AMetric::T_PX)),
              },
            });
            mWindow->show();
        } catch (const AException& e) {
            TearDown();
            GTEST_SKIP() << "Renderer is not available: " << e.getMessage();
        }
        const auto& context = *mWindow->getRenderingContext();
        if (!AString(typeid(context).name()).contains(GetParam().name)) {
            TearDown();
            GTEST_SKIP() << GetParam().name << " renderer was not selected";
        }
        frames();
    }

    void TearDown() override {
        mScroll = nullptr;
        mWindow = nullptr;
        AWindow::destroyWindowManager();
        if (mPreviousOptions) {
            ARenderingContextOptions::set(*mPreviousOptions);
            mPreviousOptions.reset();
        }
    }

    void frames() {
        AUI_REPEAT(2) { mWindow->redraw(); }
    }

    AImage screenshot() { return mWindow->getRenderingContext()->makeScreenshot(); }

    static testing::AssertionResult samePixels(const AImage& a, const AImage& b) {
        if (a.size() != b.size() || a.format() != b.format()) {
            return testing::AssertionFailure() << "different sizes or formats";
        }
        if (!std::equal(a.buffer().begin(), a.buffer().end(), b.buffer().begin())) {
            return testing::AssertionFailure() << "different pixels";
        }
        return testing::AssertionSuccess();
    }

    _<AWindow> mWindow;
    _<AScrollArea> mScroll;
    AOptional<ARenderingContextOptions> mPreviousOptions;
};

TEST_P(UIScrollAreaTexturePixelsTest, ScrolledPixelsMatchFullRedraw) {
    const auto initial = screenshot();
    ASSERT_FALSE(initial.buffer().empty());

    for (glm::ivec2 by : { glm::ivec2 { 0, 7 }, { 0, 13 }, { 0, -5 }, { 11, 0 }, { 6, 31 }, { -4, -2 }, { 0, 2 } }) {
        mScroll->scroll(by);
        mWindow->redraw();
    }
    ASSERT_EQ(glm::ivec2(mScroll->scroll()), glm::ivec2(13, 46));
    const auto scrolled = screenshot();
    ASSERT_FALSE(samePixels(initial, scrolled)) << "the scroll is not visible";

    mScroll->contents()->redraw();   // renders the whole viewport again
    frames();
    EXPECT_TRUE(samePixels(scrolled, screenshot()));
}

INSTANTIATE_TEST_SUITE_P(
    Renderers, UIScrollAreaTexturePixelsTest,
    testing::Values(
        Renderer { "OpenGL", ARenderingContextOptions::OpenGL {} },
        Renderer { "Software", ARenderingContextOptions::Software {} },
        Renderer { "Regfx", ARenderingContextOptions::Regfx {} }),
    [](const testing::TestParamInfo<Renderer>& info) { return std::string(info.param.name); });
