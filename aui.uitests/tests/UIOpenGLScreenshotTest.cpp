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

#include <gmock/gmock.h>
#include "AUI/UITest.h"
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/FontRendering.h>
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/View/ALabel.h>
#include "AUI/GL/OpenGLRenderer.h"
#include "AUI/Image/AImage.h"
#include "AUI/Platform/OpenGLRenderingContext.h"
#include "AUI/Util/UIBuildingHelpers.h"
#include <AUI/Util/Declarative/Modifiers.h>

using namespace ass;
using namespace aui;

namespace {
constexpr unsigned INSET = 30;

glm::u8vec4 pixelAt(const AImage& image, glm::uvec2 position) {
    // the screenshot is RGBA, 8 bit per channel
    const auto* pixel = reinterpret_cast<const std::uint8_t*>(image.buffer().data()) + (position.y * image.width() + position.x) * 4;
    return { pixel[0], pixel[1], pixel[2], pixel[3] };
}

testing::AssertionResult isNear(glm::u8vec4 actual, glm::u8vec4 expected, int tolerance = 2) {
    for (int i = 0; i < 4; ++i) {
        if (std::abs(int(actual[i]) - int(expected[i])) > tolerance) {
            return testing::AssertionFailure() << "pixel is (" << int(actual.r) << ", " << int(actual.g) << ", "
                                               << int(actual.b) << ", " << int(actual.a) << "), expected ("
                                               << int(expected.r) << ", " << int(expected.g) << ", "
                                               << int(expected.b) << ", " << int(expected.a) << ")";
        }
    }
    return testing::AssertionSuccess();
}
}   // namespace

/**
 * Screenshots of a real OpenGL window. Opens a real window on the user's desktop, so it's opt-in.
 */
class UIOpenGLScreenshotTest : public testing::Test {
protected:
    void SetUp() override {
        Test::SetUp();
        if (!std::getenv("AUI_TEST_REAL_WINDOWS")) {
            GTEST_SKIP() << "Opens a real window; set AUI_TEST_REAL_WINDOWS=1 to run";
        }

        mPreviousOptions = ARenderingContextOptions::get();
        ARenderingContextOptions::set({
          .initializationOrder {
            ARenderingContextOptions::OpenGL {},
          },
          .flags = ARenderContextFlags::NO_SMOOTH | ARenderContextFlags::NO_VSYNC,
        });

        try {
            AWindow::setWindowManager<AWindowManager>();
            mWindow = _new<AWindow>("Screenshot test", 320_px, 200_px);
            mWindow->show();
        } catch (const AException& e) {
            TearDown();
            GTEST_SKIP() << "GPU is not available: " << e.getMessage();
        }
        if (!dynamic_cast<OpenGLRenderer*>(&mWindow->getRenderingContext()->renderer())) {
            TearDown();
            GTEST_SKIP() << "OpenGL renderer was not selected";
        }
    }

    void TearDown() override {
        mWindow = nullptr;
        AWindow::destroyWindowManager();
        if (mPreviousOptions) {
            ARenderingContextOptions::set(*mPreviousOptions);
            mPreviousOptions.reset();
        }
        Test::TearDown();
    }

    _<AWindow> mWindow;
    AOptional<ARenderingContextOptions> mPreviousOptions;
};

TEST_F(UIOpenGLScreenshotTest, FractionalTextAdjustsEdgeCoverageWhenTheInkChanges) {
    auto label = makeView(Label { .text = "Compose" });
    mWindow->setContents(Centered {} += { label, });
    const auto sample = [&](AColor foreground, AColor background) {
        label->setModifier(Modifier {} | aui::Background { background } | FontSize { 22_px } | FontRendering::FRACTIONAL
                           | TextColor { foreground });
        mWindow->redraw();
        const auto image = mWindow->getRenderingContext()->makeScreenshot();
        const auto origin = label->getPositionInWindow();
        unsigned sum = 0;
        for (int y = 0; y < label->getHeight(); ++y) {
            for (int x = 0; x < label->getWidth(); ++x) {
                const auto red = pixelAt(image, origin + glm::ivec2(x, y)).r;
                sum += foreground == AColor::WHITE ? red : 255 - red;
            }
        }
        return sum;
    };
    const auto dark = sample(AColor::BLACK, AColor::WHITE);
    const auto light = sample(AColor::WHITE, AColor::BLACK);
    EXPECT_GT(dark, 0u);
    EXPECT_GT(light, dark);
}

TEST_F(UIOpenGLScreenshotTest, TranslucentRoundedFillKeepsLowAlphaInsideItsShape) {
    auto view = _new<AView>();
    view->setModifier(Modifier {} | FixedSize { 100_px } | SolidFill { AColor::BLACK }
                      | SolidFill { AColor(1.f, 1.f, 1.f, 0.08f), AShapeRoundedRectangle { 40_px } });
    mWindow->setContents(Centered {} += {
        view,
    });
    mWindow->redraw();
    const auto image = mWindow->getRenderingContext()->makeScreenshot();
    ASSERT_FALSE(image.buffer().empty());
    const auto center = pixelAt(image, view->getCenterPointInWindow());
    EXPECT_NEAR(int(center.r), 20, 2);
    EXPECT_EQ(pixelAt(image, view->getPositionInWindow() + glm::ivec2(2)).r, 0);
}

TEST_F(UIOpenGLScreenshotTest, HasWindowResolutionAndContent) {
    mWindow->setContents(
        Stacked {} += {
            _new<AView>() AUI_OVERRIDE_STYLE {
                    BackgroundSolid { AColor::RED },
                    Expanding(),
                },
        });
    mWindow->redraw();

    auto image = mWindow->getRenderingContext()->makeScreenshot();
    ASSERT_FALSE(image.buffer().empty());

    // the offscreen framebuffer is supersampled; the screenshot must be taken at the window's resolution.
    EXPECT_EQ(glm::ivec2(image.size()), mWindow->getSize());

    // the window keeps a margin around its contents; sample well inside of them.
    EXPECT_TRUE(isNear(pixelAt(image, { INSET, INSET }), { 255, 0, 0, 255 }));
    EXPECT_TRUE(isNear(pixelAt(image, image.size() / 2u), { 255, 0, 0, 255 }));
    EXPECT_TRUE(isNear(pixelAt(image, image.size() - (INSET + 1u)), { 255, 0, 0, 255 }));
}

TEST_F(UIOpenGLScreenshotTest, IsTopDown) {
    // red top half, blue bottom half
    mWindow->setContents(
        Vertical {} += {
            _new<AView>() AUI_OVERRIDE_STYLE {
                    BackgroundSolid { AColor::RED },
                    Expanding(),
                },
            _new<AView>() AUI_OVERRIDE_STYLE {
                    BackgroundSolid { AColor::BLUE },
                    Expanding(),
                },
        });
    mWindow->redraw();

    auto image = mWindow->getRenderingContext()->makeScreenshot();
    ASSERT_FALSE(image.buffer().empty());
    EXPECT_TRUE(isNear(pixelAt(image, { image.width() / 2, INSET }), { 255, 0, 0, 255 }));
    EXPECT_TRUE(isNear(pixelAt(image, { image.width() / 2, image.height() - INSET - 1 }), { 0, 0, 255, 255 }));
}

TEST_F(UIOpenGLScreenshotTest, DoesNotDisturbRendering) {
    mWindow->setContents(
        Stacked {} += {
            _new<AView>() AUI_OVERRIDE_STYLE {
                    BackgroundSolid { AColor::GREEN },
                    Expanding(),
                },
        });
    mWindow->redraw();
    auto first = mWindow->getRenderingContext()->makeScreenshot();
    mWindow->redraw();
    auto second = mWindow->getRenderingContext()->makeScreenshot();
    ASSERT_FALSE(first.buffer().empty());
    EXPECT_EQ(first.size(), second.size());
    EXPECT_TRUE(isNear(pixelAt(second, second.size() / 2u), { 0, 255, 0, 255 }));
}
