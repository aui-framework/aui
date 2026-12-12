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

#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/ASS/ASS.h>
#include <AUI/Render/ACanvas.hpp>
#include <AUI/Render/APaint.hpp>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ITexture.h>
#include <AUI/Image/AImage.h>

using namespace declarative;
using namespace ass;

namespace {
constexpr int VIEW_SIZE = 100;

/**
 * Draws with the canvas whatever the test gives it.
 */
class CanvasView : public AView {
public:
    using Draw = std::function<void(ARenderContext)>;

    explicit CanvasView(Draw draw) : mDraw(std::move(draw)) {}

    void render(ARenderContext ctx) override {
        AView::render(ctx);
        mDraw(ctx);
    }

private:
    Draw mDraw;
};

bool isRed(const AColor& c) { return c.r > 0.8f && c.g < 0.2f && c.b < 0.2f; }
bool isBlue(const AColor& c) { return c.b > 0.8f && c.r < 0.2f && c.g < 0.2f; }
}   // namespace

class UICanvasPrimitives : public testing::UITest {
protected:
    AColor pixel(glm::ivec2 position) {
        const auto shot = ScreenshotAnalyzer::makeScreenshot().clip(mView);
        return AColor(shot.image().get(glm::uvec2(position)));
    }

    void show(CanvasView::Draw draw) {
        mView = _new<CanvasView>(std::move(draw));
        mWindow = _new<AWindow>();
        mWindow->setContents(Centered {
          mView AUI_OVERRIDE_STYLE {
            FixedSize { AMetric(VIEW_SIZE, AMetric::T_PX) },
            BackgroundSolid { AColor::WHITE },
          },
        });
        mWindow->show();
        uitest::frame();
    }

    _<AWindow> mWindow;
    _<AView> mView;
};

/**
 * Lines and points are drawn with the color of the solid brush.
 */
TEST_F(UICanvasPrimitives, LinesUseBrushColor) {
    show([](ARenderContext ctx) {
        const glm::vec2 line[] = { { 10, 30 }, { 90, 30 } };
        ctx.canvas.lines(APaint { ASolidBrush { AColor::RED } }, line, ABorderStyle::Solid {}, 6_px);
        const glm::vec2 point[] = { { 50, 70 } };
        ctx.canvas.points(APaint { ASolidBrush { AColor::RED } }, point, 10_px);
    });
    EXPECT_TRUE(isRed(pixel({ 50, 30 }))) << pixel({ 50, 30 });
    EXPECT_TRUE(isRed(pixel({ 50, 70 }))) << pixel({ 50, 70 });
}

/**
 * A thick line whose points are just outside of the clip still covers the pixels inside of it.
 */
TEST_F(UICanvasPrimitives, ThickLineNearClipEdge) {
    show([](ARenderContext ctx) {
        ctx.canvas.pushClipRect(ARect<float>::fromTopLeftPositionAndSize({ 0, 50 }, { VIEW_SIZE, 50 }));
        const glm::vec2 line[] = { { 10, 46 }, { 90, 46 } };
        ctx.canvas.lines(APaint { ASolidBrush { AColor::RED } }, line, ABorderStyle::Solid {}, 16_px);
        ctx.canvas.popClipRect();
    });
    EXPECT_TRUE(isRed(pixel({ 50, 51 }))) << pixel({ 50, 51 });
    EXPECT_FALSE(isRed(pixel({ 50, 45 }))) << "clipped";
}

/**
 * A clip made with a rotation clips by the rotated rect, not by its bounding box.
 */
TEST_F(UICanvasPrimitives, RotatedClip) {
    show([](ARenderContext ctx) {
        auto saved = ctx.canvas.save();
        ctx.canvas.translate({ VIEW_SIZE / 2, VIEW_SIZE / 2 });
        ctx.canvas.rotate(AAngleRadians(glm::radians(45.f)));
        ctx.canvas.translate({ -VIEW_SIZE / 4, -VIEW_SIZE / 4 });
        // a diamond of the diagonal ~71px around the center
        ctx.canvas.pushClipRect(ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, { VIEW_SIZE / 2, VIEW_SIZE / 2 }));
        ctx.canvas.setTransformForced(glm::mat4(1.f));
        ctx.canvas.rectangle(APaint { ASolidBrush { AColor::RED } }, { -VIEW_SIZE, -VIEW_SIZE }, { VIEW_SIZE * 4, VIEW_SIZE * 4 });
        ctx.canvas.restore(saved);
    });
    EXPECT_TRUE(isRed(pixel({ VIEW_SIZE / 2, VIEW_SIZE / 2 }))) << "center";
    // inside of the bounding box of the diamond, outside of the diamond
    EXPECT_FALSE(isRed(pixel({ 20, 20 }))) << pixel({ 20, 20 });
    EXPECT_FALSE(isRed(pixel({ 80, 80 }))) << pixel({ 80, 80 });
}

/**
 * A textured brush shows the texture the same way up in a rectangle and in a rounded rectangle.
 */
TEST_F(UICanvasPrimitives, TexturedRectanglesSameOrientation) {
    _<ITexture> texture;
    show([&](ARenderContext ctx) {
        if (!texture) {
            AImage image({ 4, 4 }, APixelFormat::R8G8B8A8_UNORM);
            for (unsigned y = 0; y < 4; ++y) {
                for (unsigned x = 0; x < 4; ++x) {
                    image.set({ x, y }, y < 2 ? AColor::RED : AColor::BLUE);   // red on top
                }
            }
            texture = ctx.backend.createTexture({ 4, 4 }, APixelFormat::R8G8B8A8_UNORM, TextureFilter::NEAREST);
            texture->upload(image);
        }
        APaint paint { ATexturedBrush { texture } };
        ctx.canvas.rectangle(paint, { 0, 0 }, { 40, 40 });
        ctx.canvas.roundedRectangle(paint, { 50, 0 }, { 40, 40 }, 4.f);
    });
    EXPECT_TRUE(isRed(pixel({ 20, 5 }))) << "rectangle " << pixel({ 20, 5 });
    EXPECT_TRUE(isBlue(pixel({ 20, 35 }))) << "rectangle " << pixel({ 20, 35 });
    EXPECT_TRUE(isRed(pixel({ 70, 5 }))) << "rounded rectangle " << pixel({ 70, 5 });
    EXPECT_TRUE(isBlue(pixel({ 70, 35 }))) << "rounded rectangle " << pixel({ 70, 35 });
}
