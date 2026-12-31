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

#pragma once

#include <AUI/Util/AWordWrappingEngine.h>
#include <AUI/View/AViewContainer.h>
#include <AUI/Font/IFontView.h>
#include <initializer_list>
#include <limits>
#include <variant>
#include <AUI/Enum/WordBreak.h>
#include <AUI/Enum/VerticalAlign.h>

namespace aui::detail {
class TextBaseEntry : public AWordWrappingEngineBase::Entry {
public:
    virtual size_t getCharacterCount() = 0;

    /**
     * @return position of the character's left top corner, in fractions of a pixel
     */
    virtual glm::vec2 getPosByIndex(size_t characterIndex) = 0;
    virtual void appendTo(std::u32string& dst) = 0;
    virtual void erase(size_t begin, AOptional<size_t> end) {}

    struct StopLineScanningHint {};
    using HitTestResult = std::variant<std::nullopt_t, size_t, StopLineScanningHint>;
    virtual HitTestResult hitTest(glm::vec2 position) { return std::nullopt; }
};

class CharEntry : public TextBaseEntry {
private:
    IFontView* mText;
    char32_t mChar;
    glm::vec2 mPosition {};

    float charWidth() const { return mText->getFontStyle().measureWidth(std::u32string_view(&mChar, 1)); }

public:
    CharEntry(IFontView* text, char32_t ch) : mText(text), mChar(ch) {}

    glm::vec2 getSize() override {
        return { charWidth(), mText->getFontStyle().size };
    }

    void setPosition(glm::vec2 position) override { mPosition = position; }

    const glm::vec2& getPosition() const { return mPosition; }

    char32_t getChar() const { return mChar; }

    size_t getCharacterCount() override { return 1; }

    glm::vec2 getPosByIndex(size_t characterIndex) override {
        return mPosition + glm::vec2 { float(characterIndex) * charWidth(), 0 };
    }

    void appendTo(std::u32string& dst) override { dst += mChar; }
};
class WordEntry : public TextBaseEntry {
protected:
    IFontView* mText;
    std::u32string mWord;
    glm::vec2 mPosition {};

public:
    WordEntry(IFontView* text, std::u32string word) : mText(text), mWord(std::move(word)) {}

    WordEntry(IFontView* text, AString word) : mText(text), mWord() { mWord = word.toUtf32(); }

    glm::vec2 getSize() override { return { mText->getFontStyle().measureWidth(mWord), mText->getFontStyle().size }; }

    const std::u32string& getWord() const { return mWord; }

    std::u32string& getWord() { return mWord; }

    [[nodiscard]]
    glm::vec2 getPosition() const {
        return mPosition;
    }

    void setPosition(glm::vec2 position) override {
        TextBaseEntry::setPosition(position);
        mPosition = position;
    }

    size_t getCharacterCount() override { return mWord.size(); }

    glm::vec2 getPosByIndex(size_t characterIndex) override {
        return mPosition + glm::vec2 {
            mText->getFontStyle().measureWidth(std::u32string_view(mWord).substr(0, characterIndex)), 0
        };
    }

    void appendTo(std::u32string& dst) override { dst += mWord; }

    void erase(size_t begin, AOptional<size_t> end) override {
        mWord.erase(mWord.begin() + begin, mWord.begin() + end.valueOr(mWord.length()));
    }
};

class WhitespaceEntry : public TextBaseEntry {
private:
    IFontView* mText;
    glm::vec2 mPosition {};

public:
    WhitespaceEntry(IFontView* text) : mText(text) {}

    glm::vec2 getSize() override { return { mText->getFontStyle().getSpaceWidth(), mText->getFontStyle().size }; }

    void setPosition(glm::vec2 position) override { mPosition = position; }

    bool escapesEdges() override { return true; }

    ~WhitespaceEntry() override = default;

    size_t getCharacterCount() override { return 1; }

    glm::vec2 getPosByIndex(size_t characterIndex) override {
        return mPosition + glm::vec2 { float(characterIndex) * mText->getFontStyle().getSpaceWidth(), 0 };
    }

    void appendTo(std::u32string& dst) override { dst += U' '; }
};

class NextLineEntry : public TextBaseEntry {
private:
    IFontView* mText;
    glm::vec2 mPosition {};

public:
    NextLineEntry(IFontView* text) : mText(text) {}

    bool forcesNextLine() const override { return true; }

    glm::vec2 getSize() override { return { 0, mText->getFontStyle().size }; }

    void setPosition(glm::vec2 position) override { mPosition = position; }

    ~NextLineEntry() override = default;

    size_t getCharacterCount() override { return 1; }

    glm::vec2 getPosByIndex(size_t characterIndex) override {
        return mPosition + glm::vec2 { float(characterIndex) * mText->getFontStyle().getSpaceWidth(), 0 };
    }

    void appendTo(std::u32string& dst) override { dst += U'\n'; }
};
}   // namespace aui::detail

/**
 * @brief Base class for AText without public APIs.
 */
template <typename WordWrappingEngine = AWordWrappingEngine<>>
class API_AUI_VIEWS ATextBase : public AViewContainerBase, public IFontView {
public:
    using Entries = typename WordWrappingEngine::Entries;

    ATextBase() = default;
    ~ATextBase() override = default;

    void render(ARenderContext context) override {
        AViewContainerBase::render(context);

        doDrawString(context);
    }

    void setVerticalAlign(VerticalAlign verticalAlign) {
        if (mVerticalAlign == verticalAlign) {
            return;
        }
        mVerticalAlign = verticalAlign;
        invalidateFont();
    }

    void doDrawString(ARenderContext& context) {
        if (!mPrerenderedString) {
            prerenderString(context);
        }
        if (mPrerenderedString) {
            mPrerenderedString->draw(context.canvas);
        }
    }

    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        const auto minMax = onComputeIntrinsicMinMaxAxis(constraints.isUnlimitedBlock() ? -1 : constraints.maxBlock);
        int width = minMax.max;
        if (!constraints.isUnlimitedInline()) {
            width = std::min(width, constraints.maxInline);
        }
        width = std::max({ width, minMax.min, constraints.minInline });

        int height = 0;
        int occupiedWidth = width;
        if (auto measured = measureLayoutForWidth(width)) {
            height = measured->y + getFontStyle().getDescenderHeight();
            if (shrinksToOccupiedWidth()) {
                occupiedWidth = std::min(std::max(measured->x, minMax.min), width);
            }
        }
        return { occupiedWidth, glm::max(height, constraints.minBlock) };
    }

    /**
     * @brief Whether this view may report less than the width it was offered, when the text does not fill it.
     * @details
     * Editable views want to keep the whole width: clicking to the right of the last character must still hit them.
     */
    virtual bool shrinksToOccupiedWidth() const { return true; }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override {
        int preferredWidth = getPreferredWidth();
        return {
            .min = preferredWidth,
            .max = preferredWidth,
        };
    }

    int getPreferredWidth() {
        // summed in the order the engine sums them, so that the engine fits the line into the width it reports
        float max = 0;
        float accumulator = 0;
        for (const auto& e : mEngine.entries()) {
            if (e->forcesNextLine()) {
                max = glm::max(max, accumulator);
                accumulator = 0;
                continue;
            }
            accumulator += e->getSize().x;
        }
        return int(glm::ceil(glm::max(max, accumulator)));
    }

    void invalidateFont() override {
        mPrerenderedString.reset();
        requestLayout();
    }

protected:
    void commitStyle() override {
        AView::commitStyle();
        getFontStyle().color = textColor();
        commitStyleFont();
    }

    void invalidateAllStyles() override {
        invalidateAllStylesFont();
        AViewContainerBase::invalidateAllStyles();
    }

    virtual void fillStringCanvas(const _<IRenderer::IMultiStringCanvas>& canvas) = 0;

    void prerenderString(ARenderContext ctx) {
        performLayout();
        {
            auto multiStringCanvas = ctx.canvas.newMultiStringCanvas(getFontStyle());
            fillStringCanvas(multiStringCanvas);
            mPrerenderedString = multiStringCanvas->finalize();
        }
    }

    virtual void clearContent() { mPrerenderedString = nullptr; }

    void requestLayout() override {
        mPrerenderedString.reset();
        AViewContainerBase::requestLayout();
    }

    void onLayout(glm::ivec2 size) override {
        AViewContainerBase::onLayout(size);
        mPrerenderedString = nullptr;
    }

protected:
    WordWrappingEngine mEngine;
    VerticalAlign mVerticalAlign = VerticalAlign::DEFAULT;

    _<IRenderer::IPrerenderedString> mPrerenderedString;

    void performLayout() { performLayoutForWidth(getSize().x - mPadding.horizontal()); }

    /**
     * @brief Lays the text out for the given width without writing positions, reporting the space it occupies.
     */
    AOptional<glm::ivec2> measureLayoutForWidth(int width) {
        APerformanceSection s("ATextBase::measureLayoutForWidth");
        mEngine.setTextAlign(getFontStyle().align);
        mEngine.setLineHeight(getFontStyle().lineSpacing);
        mEngine.performLayout({ 0, 0 }, { std::max(0, width), std::numeric_limits<int>::max() / 4 }, false);
        auto height = mEngine.height();
        if (!height) {
            return std::nullopt;
        }
        return glm::ivec2 { mEngine.width().valueOr(0), *height };
    }

    void performLayoutForWidth(int width) {
        APerformanceSection s("ATextBase::performLayout");
        mEngine.setTextAlign(getFontStyle().align);
        mEngine.setLineHeight(getFontStyle().lineSpacing);
        mEngine.performLayout(
            { mPadding.left, mPadding.top }, { std::max(0, width), std::numeric_limits<int>::max() / 4 });
    }
};
