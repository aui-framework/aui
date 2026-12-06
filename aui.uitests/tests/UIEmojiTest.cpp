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

#if AUI_PLATFORM_LINUX

#include <AUI/UITest.h>
#include <AUI/UITestState.h>
#include <AUI/GL/OpenGLRenderer.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <AUI/Font/AFontStyle.h>
#include <AUI/Platform/AFontManager.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <fontconfig/fontconfig.h>
#include <algorithm>
#include <array>
#include <memory>
#include <cstdlib>

using namespace ass;
using namespace declarative;

namespace {

// Two-glyph subset of Noto Color Emoji 2.057, source commit
// https://github.com/googlefonts/noto-emoji/tree/fc4ca365e7c20e78278ae702aa20434bfe704c8f
// Generated with fonttools subset --unicodes=U+1F44B,U+1F600 --layout-features='',
// with family names changed to AUI Test Emoji. Redistribution license: assets/emoji/OFL.txt.
const APath EMOJI_FONT_PATH = APath(__FILE__).parent() / "assets/emoji/ColorEmoji.ttf";
constexpr std::array FONT_RENDERING_MODES {
    FontRendering::NEAREST, FontRendering::ANTIALIASING, FontRendering::SUBPIXEL,
};

struct EmojiFonts {
    using ConfigPtr = std::unique_ptr<FcConfig, decltype(&FcConfigDestroy)>;
    ConfigPtr previous { nullptr, FcConfigDestroy };
    ConfigPtr config { nullptr, FcConfigDestroy };
    std::unique_ptr<AFontManager> manager;
    _<AFont> regular;
    _<AFont> emoji;

    void setUp() {
        // Do not let this private fontconfig list affect the process-wide font manager.
        AFontManager::inst();
        previous.reset(FcConfigReference(FcConfigGetCurrent()));
        config.reset(FcConfigCreate());
        ASSERT_NE(config, nullptr);
        ASSERT_TRUE(FcConfigAppFontAddFile(config.get(),
            reinterpret_cast<const FcChar8*>(EMOJI_FONT_PATH.toStdString().c_str())));
        ASSERT_TRUE(FcConfigSetCurrent(config.get()));
        manager = std::make_unique<AFontManager>();
        regular = _new<AFont>(manager.get(), AUrl(":uni/font/Roboto.ttf"));
        emoji = _new<AFont>(manager.get(), EMOJI_FONT_PATH);
    }

    ~EmojiFonts() {
        regular = nullptr;
        emoji = nullptr;
        manager.reset();
        if (previous) {
            FcConfigSetCurrent(previous.get());
        }
    }
};

class EmojiCanvas : public AView {
public:
    AFontStyle style;
    AColor tint = AColor::RED;
    AColor background = AColor::WHITE;
    AVector<AString> strings { "\xf0\x9f\x91\x8b" };
    bool growAtlas = false;

    void render(ARenderContext context) override {
        AView::render(context);
        context.render.setColor(AColor::WHITE);
        context.render.rectangle(ASolidBrush { background }, { 0, 0 }, getSize());
        context.render.setColor(tint);
        auto canvas = context.render.newMultiStringCanvas(style);
        for (const auto& text : strings) {
            canvas->addString({ 20, 75 }, text);
        }
        auto prepared = canvas->finalize();
        if (growAtlas) {
            auto other = context.render.newMultiStringCanvas(style);
            other->addString({ 0, 75 }, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()");
            other->finalize();
        }
        prepared->draw();
    }
};

}   // namespace

class UIEmoji : public testing::UITest {
protected:
    EmojiFonts mFonts;
    _<AWindow> mWindow;
    AOptional<ARenderingContextOptions> mPreviousOptions;

    void SetUp() override {
        UITest::SetUp();
        // Match the existing native screenshot tests' opt-in, while keeping CI headless by default.
        if (std::getenv("AUI_TEST_REAL_WINDOWS")) {
            UITestState::endUITest();
            mPreviousOptions = ARenderingContextOptions::get();
            ARenderingContextOptions::set({
                .initializationOrder { ARenderingContextOptions::OpenGL {} },
                .flags = ARenderContextFlags::NO_SMOOTH | ARenderContextFlags::NO_VSYNC,
            });
            AWindow::setWindowManager<AWindowManager>();
        }
        mFonts.setUp();
    }

    void TearDown() override {
        UITest::TearDown();
        if (mPreviousOptions) {
            ARenderingContextOptions::set(*mPreviousOptions);
        }
    }

    AImage screenshot(const _<EmojiCanvas>& view) {
        if (!mWindow) {
            mWindow = _new<AWindow>("Emoji rendering", 360_px, 160_px);
            mWindow->show();
        }
        view->setFixedSize({ 320, 120 });
        mWindow->setContents(Stacked { view, });
        uitest::frame();
        if (mPreviousOptions) {
            EXPECT_NE(dynamic_cast<OpenGLRenderer*>(&mWindow->getRenderingContext()->renderer()), nullptr);
        }
        return ScreenshotAnalyzer::makeScreenshot().clip(view).image();
    }

    _<EmojiCanvas> canvas(FontRendering mode) {
        auto view = _new<EmojiCanvas>();
        view->style.font = mFonts.regular;
        view->style.size = 34;
        view->style.fontRendering = mode;
        return view;
    }
};

TEST_F(UIEmoji, BitmapGlyphsScaleAtTextSizesInEveryRenderingMode) {
    for (auto mode : FONT_RENDERING_MODES) {
        for (unsigned size : { 12u, 20u, 34u, 64u, 160u }) {
            SCOPED_TRACE(static_cast<int>(mode));
            SCOPED_TRACE(size);
            auto entry = mFonts.emoji->getFontEntry({ .size = size, .fr = mode });
            const auto& glyph = mFonts.emoji->getCharacter(entry, U'\U0001f44b');
            ASSERT_FALSE(glyph.glyphFailed);
            ASSERT_NE(glyph.image, nullptr);
            EXPECT_EQ(glyph.image->format(), APixelFormat::RGBA_BYTE);
            EXPECT_GE(glyph.image->height(), size / 2u);
            EXPECT_LE(glyph.image->height(), size * 2u);
            EXPECT_GT(glyph.horizontal.advance, size * 0.5f);
            EXPECT_LT(glyph.horizontal.advance, size * 2.f);
        }
    }
}

TEST_F(UIEmoji, ColorAndTransparencyMatchTheSourcePng) {
    auto entry = mFonts.emoji->getFontEntry({ .size = 109, .fr = FontRendering::ANTIALIASING });
    const auto& glyph = mFonts.emoji->getCharacter(entry, U'\U0001f44b');
    ASSERT_NE(glyph.image, nullptr);
    ASSERT_EQ(glyph.image->size(), glm::uvec2(136, 128));
    ASSERT_EQ(glyph.image->format(), APixelFormat::RGBA_BYTE);
    // Independently decoded pixels from the fixture's original CBDT PNG, before FreeType premultiplication.
    const auto palm = glyph.image->get({ 68, 64 });
    EXPECT_NEAR(palm.r, 1.f, 1.f / 255.f);
    EXPECT_NEAR(palm.g, 202.f / 255.f, 1.f / 255.f);
    EXPECT_NEAR(palm.b, 40.f / 255.f, 1.f / 255.f);
    EXPECT_FLOAT_EQ(palm.a, 1.f);
    const auto edge = glyph.image->get({ 91, 6 });
    EXPECT_NEAR(edge.r, 176.f / 255.f, 2.f / 255.f);
    EXPECT_NEAR(edge.g, 190.f / 255.f, 2.f / 255.f);
    EXPECT_NEAR(edge.b, 197.f / 255.f, 2.f / 255.f);
    EXPECT_NEAR(edge.a, 133.f / 255.f, 1.f / 255.f);
}

TEST_F(UIEmoji, FindsEmojiWithNoCjkFontInstalled) {
    auto entry = mFonts.regular->getFontEntry({ .size = 20, .fr = FontRendering::ANTIALIASING });
    const auto& glyph = mFonts.regular->getCharacter(entry, U'\U0001f44b');
    ASSERT_NE(glyph.image, nullptr);
    EXPECT_EQ(glyph.image->format(), APixelFormat::RGBA_BYTE);
    auto directEntry = mFonts.emoji->getFontEntry(entry.first);
    const auto& direct = mFonts.emoji->getCharacter(directEntry, U'\U0001f44b');
    ASSERT_NE(direct.image, nullptr);
    EXPECT_EQ(glyph.image->size(), direct.image->size());
    EXPECT_FLOAT_EQ(glyph.horizontal.advance, direct.horizontal.advance);
    EXPECT_TRUE(std::equal(glyph.image->buffer().begin(), glyph.image->buffer().end(),
                           direct.image->buffer().begin(), direct.image->buffer().end()));
}

TEST_F(UIEmoji, AlternatingBitmapSizesDoNotChangeOrdinaryTextMetrics) {
    auto ordinaryEntry = mFonts.regular->getFontEntry({ .size = 20, .fr = FontRendering::SUBPIXEL });
    const auto advance = mFonts.regular->getCharacter(ordinaryEntry, U'A').horizontal.advance;
    const auto kerning = mFonts.regular->getKerning(U'A', U'V', 20);
    for (unsigned size : { 12u, 64u, 20u, 34u, 12u, 20u }) {
        auto entry = mFonts.regular->getFontEntry({ .size = size, .fr = FontRendering::SUBPIXEL });
        const auto& glyph = mFonts.regular->getCharacter(entry, U'\U0001f600');
        ASSERT_NE(glyph.image, nullptr);
        EXPECT_EQ(glyph.image->format(), APixelFormat::RGBA_BYTE);
        EXPECT_LT(glyph.horizontal.advance, size * 2.f);
        EXPECT_FLOAT_EQ(mFonts.regular->getCharacter(ordinaryEntry, U'A').horizontal.advance, advance);
        EXPECT_EQ(mFonts.regular->getKerning(U'A', U'V', 20), kerning);
    }
}

TEST_F(UIEmoji, IntrinsicColorIgnoresTextTintAndHonorsOpacity) {
    for (auto mode : FONT_RENDERING_MODES) {
        for (const auto background : { AColor::WHITE, AColor::BLACK }) {
            for (float opacity : { 0.5f, 1.f }) {
                SCOPED_TRACE(static_cast<int>(mode));
                SCOPED_TRACE(opacity);
                auto view = canvas(mode);
                view->background = background;
                view->tint = { 1.f, 0.f, 1.f, opacity };
                const auto& glyph = view->style.getCharacter(U'\U0001f44b');
                ASSERT_NE(glyph.image, nullptr);
                ASSERT_EQ(glyph.image->format(), APixelFormat::RGBA_BYTE);
                const auto image = screenshot(view);
                const glm::ivec2 position = glm::vec2(20, 75) +
                    glm::vec2(glyph.horizontal.bearing.x, -glyph.horizontal.bearing.y);
                float largestError = 0.f;
                unsigned coloredPixels = 0;
                for (unsigned y = 0; y < glyph.image->height(); ++y) {
                    for (unsigned x = 0; x < glyph.image->width(); ++x) {
                        const auto source = glyph.image->get({ x, y });
                        if (source.a < 0.1f || source.r - source.b < 0.1f) {
                            continue;
                        }
                        ++coloredPixels;
                        const auto expected = glm::vec3(source) * source.a * opacity +
                            glm::vec3(background) * (1.f - source.a * opacity);
                        const auto actual = glm::vec3(image.get(position + glm::ivec2(x, y)));
                        const auto error = glm::abs(actual - expected);
                        largestError = std::max({ largestError, error.r, error.g, error.b });
                    }
                }
                EXPECT_GT(coloredPixels, 20u) << "Expected the yellow hand, not a missing-glyph box";
                EXPECT_LT(largestError, 0.02f);
            }
        }
    }
}

TEST_F(UIEmoji, MixedGlyphOrderSurvivesAtlasGrowth) {
    for (bool growAtlas : { false, true }) {
        for (bool colorLast : { false, true }) {
            auto view = canvas(FontRendering::ANTIALIASING);
            view->growAtlas = growAtlas;
            view->strings = colorLast ? AVector<AString> { "\xf0\x9f\x91\x8b", "A", "\xf0\x9f\x91\x8b" }
                                     : AVector<AString> { "A", "\xf0\x9f\x91\x8b", "A" };
            const auto& mask = view->style.getCharacter(U'A');
            const auto& color = view->style.getCharacter(U'\U0001f44b');
            ASSERT_NE(mask.image, nullptr);
            ASSERT_NE(color.image, nullptr);
            ASSERT_EQ(color.image->format(), APixelFormat::RGBA_BYTE);
            const auto image = screenshot(view);
            const glm::ivec2 maskPosition = glm::vec2(20, 75) +
                glm::vec2(mask.horizontal.bearing.x, -mask.horizontal.bearing.y);
            const glm::ivec2 colorPosition = glm::vec2(20, 75) +
                glm::vec2(color.horizontal.bearing.x, -color.horizontal.bearing.y);
            unsigned overlaps = 0;
            float largestError = 0.f;
            for (unsigned y = 0; y < mask.image->height(); ++y) {
                for (unsigned x = 0; x < mask.image->width(); ++x) {
                    const auto target = maskPosition + glm::ivec2(x, y);
                    const auto relative = target - colorPosition;
                    if (glm::any(glm::lessThan(relative, glm::ivec2(0))) ||
                        glm::any(glm::greaterThanEqual(relative, glm::ivec2(color.image->size())))) {
                        continue;
                    }
                    const auto source = color.image->get(relative);
                    if (mask.image->get({ x, y }).r < 0.99f || source.a < 0.99f || source.g < 0.2f) {
                        continue;
                    }
                    ++overlaps;
                    const auto expected = colorLast ? glm::vec3(source) : glm::vec3(view->tint);
                    const auto error = glm::abs(glm::vec3(image.get(target)) - expected);
                    largestError = std::max({ largestError, error.r, error.g, error.b });
                }
            }
            EXPECT_GT(overlaps, 0u);
            EXPECT_LT(largestError, 0.02f) << "Mixed text must retain glyph draw order";
        }
    }
}

#endif
