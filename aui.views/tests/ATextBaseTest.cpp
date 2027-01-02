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
#include <AUI/View/ATextBase.h>
#include <AUI/View/AText.h>
#include <AUI/Image/AImage.h>

namespace {

class TestEntry : public AWordWrappingEngineBase::Entry {
public:
    explicit TestEntry(glm::ivec2 size, bool forcesNextLine = false)
        : mSize(size), mForcesNextLine(forcesNextLine) {}

    glm::ivec2 getSize() override {
        return mSize;
    }

    void setPosition(glm::ivec2 position) override {
        mLastPosition = position;
        ++mSetPositionCalls;
    }

    [[nodiscard]]
    bool forcesNextLine() const override {
        return mForcesNextLine;
    }

    int setPositionCalls() const {
        return mSetPositionCalls;
    }

private:
    glm::ivec2 mSize;
    bool mForcesNextLine = false;
    glm::ivec2 mLastPosition = {};
    int mSetPositionCalls = 0;
};

class TestTextBase : public ATextBase<> {
public:
    void setEntries(Entries entries) {
        mEngine.setEntries(std::move(entries));
    }

    void performStoredLayoutForWidthForTest(int width) {
        performLayoutForWidth(width);
    }

protected:
    void fillStringCanvas(const _<IRenderer::IMultiStringCanvas>& canvas) override {
    }
};

}   // namespace

TEST(ATextBase, IntrinsicWidthIgnoresPaddingAndMaxSize) {
    auto line1a = _new<TestEntry>(glm::ivec2 { 10, 10 });
    auto line1b = _new<TestEntry>(glm::ivec2 { 15, 10 });
    auto lineBreak = _new<TestEntry>(glm::ivec2 { 0, 10 }, true);
    auto line2 = _new<TestEntry>(glm::ivec2 { 40, 10 });

    TestTextBase text;
    text.setPadding({ .left = 7, .right = 9, .top = 3, .bottom = 5 });
    text.setMaxSize({ 20, 100 });
    text.setEntries({ line1a, line1b, lineBreak, line2 });

    EXPECT_EQ(text.onComputeIntrinsicMinMaxAxis(-1).max, 40);
}

TEST(ATextBase, IntrinsicHeightMeasurementDoesNotStoreLayout) {
    auto left = _new<TestEntry>(glm::ivec2 { 15, 10 });
    auto right = _new<TestEntry>(glm::ivec2 { 15, 10 });

    TestTextBase text;
    text.setEntries({ left, right });

    EXPECT_GT(text.measure(AConstraints::fixedInline(20)).y, 0);
    EXPECT_EQ(left->setPositionCalls(), 0);
    EXPECT_EQ(right->setPositionCalls(), 0);

    text.performStoredLayoutForWidthForTest(20);
    EXPECT_GT(left->setPositionCalls(), 0);
    EXPECT_GT(right->setPositionCalls(), 0);
}

TEST(AText, MinContentWidthUsesLongestWordForNormalWordBreak) {
    AText text;
    text.setString("aa longest bbb", { WordBreak::NORMAL });

    const auto minMax = text.computeMinMaxAxis();

    EXPECT_GE(minMax.min, text.getFontStyle().getWidth(U"longest"));
    EXPECT_GE(minMax.max, minMax.min);
}

TEST(ATextBaseTest, FractionalLetterSpacingMatchesPaintAndMeasurement) {
    AFontStyle style;
    const auto width = style.getWidth(U"Я ЯЯ");
    style.letterSpacing = 0.75f;
    EXPECT_EQ(style.getWidth(U"Я ЯЯ"), width + 3);
    EXPECT_EQ(style.getWidth(AStringView("Я ЯЯ")), width + 3);
    EXPECT_EQ(style.getWidth(U"Я ЯЯ\nA"), width + 3);
    struct Visitor {
        void onSymbolAdded(glm::ivec2) {}
        void onNextLine() {}
        void onGlyph(glm::ivec2, AFont::Character&, AFont::FontEntry&, AChar) {}
    } visitor;
    int x = 0;
    int y = 0;
    style.walkString({}, std::u32string_view(U"Я ЯЯ"), x, y, visitor);
    EXPECT_EQ(x, width + 3);
}

TEST(ATextBaseTest, FractionalSizeKeepsDistinctGlyphsAndMatchesPlacement) {
    AFontStyle style { .size = 17.f, .fontRendering = FontRendering::FRACTIONAL };
    constexpr auto text = std::u32string_view(U"WWW WWW WWW WWW");
    const auto integral = style.getWidth(text);
    const auto wholeKey = style.getFontEntry().first;
    style.size = 17.5f;
    const auto fractional = style.getWidth(text);
    const auto halfKey = style.getFontEntry().first;
    EXPECT_GT(fractional, integral);
    EXPECT_LT(wholeKey, halfKey);
    EXPECT_EQ(halfKey.size64(), 17 * 64 + 32);
    struct Visitor {
        void onSymbolAdded(glm::ivec2) {}
        void onNextLine() {}
        void onGlyph(glm::ivec2, AFont::Character&, AFont::FontEntry&, AChar) {}
    } visitor;
    int x = 0;
    int y = 0;
    style.walkString({}, text, x, y, visitor);
    EXPECT_EQ(x, fractional);
    style.size = 17.f;
    EXPECT_EQ(style.getWidth(text), integral);
    style.size = 17.5f;
    EXPECT_EQ(style.getWidth(text), fractional);
}

TEST(ATextBaseTest, IntegerRasterizationModesKeepWholePixelSizes) {
    for (auto mode : { FontRendering::NEAREST, FontRendering::ANTIALIASING, FontRendering::SUBPIXEL }) {
        const auto key = AFont::FontKey::fromPixels(17.5f, mode);
        EXPECT_EQ(key.size64(), 17 * 64);
    }
}

TEST(ATextBaseTest, FractionalGlyphPlacementUsesDistinctCoverage) {
    AFontStyle style { .size = 17.f, .fontRendering = FontRendering::FRACTIONAL };
    const auto entry = style.getFontEntry();
    const float advance =
        style.font->getCharacterMetrics(entry, U'W').advance + style.font->getKerning(U'W', U'W', entry.first).x;
    style.letterSpacing = std::ceil(advance) + 0.25f - advance;

    struct Visitor {
        AVector<_<AImage>> images;
        void onSymbolAdded(glm::ivec2) {}
        void onNextLine() {}
        void onGlyph(glm::ivec2, AFont::Character& glyph, AFont::FontEntry&, AChar) {
            images.push_back(glyph.image);
        }
    } visitor;
    int x = 0;
    int y = 0;
    constexpr auto TEXT = std::u32string_view(U"WW");
    style.walkString({}, TEXT, x, y, visitor);

    EXPECT_EQ(x, style.getWidth(TEXT));
    ASSERT_EQ(visitor.images.size(), 2);
    EXPECT_FALSE(std::ranges::equal(visitor.images[0]->buffer(), visitor.images[1]->buffer()));
}
