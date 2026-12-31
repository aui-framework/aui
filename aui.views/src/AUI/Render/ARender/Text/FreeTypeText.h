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

#pragma once

#include <string_view>
#include <glm/glm.hpp>
#include <AUI/Common/AMap.h>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Font/AFont.h>
#include <AUI/Font/AFontStyle.h>
#include <AUI/Font/ITextEngine.h>
#include <AUI/Image/AImage.h>

/**
 * Text of ARender: glyphs are rasterized one by one with FreeType, strings are laid out by advances and kerning.
 */
namespace aui {

struct FreeTypeGlyph {
    /**
     * @brief Bitmap of the glyph, null when it has no pixels (a space).
     */
    _<AImage> image;

    /**
     * @brief Distance from the pen position on the baseline to the left top corner of the bitmap.
     */
    glm::vec2 bearing {};

    /**
     * @brief Distance the pen moves by.
     */
    float advance = 0.f;

    /**
     * @brief The font has no usable glyph: the space width is used instead of the advance.
     */
    bool failed = false;

    [[nodiscard]]
    bool empty() const {
        return image == nullptr;
    }

    [[nodiscard]]
    float effectiveAdvance(float spaceWidth) const {
        if (!empty()) return advance;
        if (failed) return spaceWidth;
        // combining marks, ZWJ, variation selectors legitimately have no advance
        return advance > 0.f ? advance : 0.f;
    }
};

class API_AUI_VIEWS FreeTypeGlyphCache {
public:
    explicit FreeTypeGlyphCache(AFont& font) : mFont(font) {}

    FreeTypeGlyph& glyph(unsigned size, FontRendering rendering, AChar c);

    float kerning(char32_t left, char32_t right, unsigned size);

private:
    FreeTypeGlyph render(unsigned size, FontRendering rendering, AChar c);

    AFont& mFont;
    AMap<unsigned, AMap<char32_t, FreeTypeGlyph>> mGlyphs;
    unsigned mFacePixelSize = 0;
};

class API_AUI_VIEWS FreeTypeTextEngine : public ITextEngine {
public:
    float measureLine(const AFontStyle& style, std::u32string_view line) override;

    float spaceWidth(const AFontStyle& style) override { return float(style.size) * 10.f / 23.f; }
};

/**
 * @brief Lays out the string, reporting symbol positions and glyphs to the callback.
 * @param position the pen position the string starts at; glyphs are placed on whole pixels
 */
template <class UnicodeString, class Callback>
void walkString(const AFontStyle& style, const glm::vec2& position, const UnicodeString& text, int& outAdvanceX,
                int& outAdvanceY, Callback& callback) {
    auto& cache = style.font->glyphCache();
    const bool hasKerning = style.font->isHasKerning();
    const int spaceWidthPx = style.size * 10 / 23;
    const float spaceWidth = float(spaceWidthPx);
    const int lineHeight = style.getLineHeight();

    // Positions are floored, not truncated: advance can be negative when
    // text is scrolled/clipped off the left edge. Matches SoftwareRenderer.
    const auto toPixel = [](float v) { return int(glm::floor(v)); };

    const auto kerningFor = [&](auto i, AChar c) -> float {
        if (!hasKerning) return 0.f;
        auto next = std::next(i);
        if (next == text.end()) return 0.f;
        return cache.kerning(c, *next, style.size);
    };

    int advanceX = int(glm::ceil(position.x));
    int advanceY = toPixel(position.y);
    float advance = position.x;
    for (auto i = text.begin(); i != text.end(); ++i) {
        AChar c = *i;
        if (c == '\n') {
            callback.onSymbolAdded({ toPixel(advance), advanceY });
            advanceX = (glm::max)(advanceX, int(glm::ceil(advance)));
            advance = position.x;
            advanceY += lineHeight;
            callback.onNextLine();
        } else {
            FreeTypeGlyph& ch = cache.glyph(style.size, style.fontRendering, c);
            if (ch.empty()) {
                callback.onSymbolAdded({ toPixel(advance), advanceY });
                advance += kerningFor(i, c);
                advance += ch.effectiveAdvance(spaceWidth);
                continue;
            }
            glm::ivec2 pos { toPixel(advance), advanceY };
            pos.x += ch.bearing.x;
            pos.y -= ch.bearing.y;
            callback.onSymbolAdded({ pos });
            if (advance >= 0 && advance <= 99999) {
                callback.onGlyph(pos, ch, c);
            }
            advance += kerningFor(i, c);
            advance += ch.advance;
        }
    }

    callback.onSymbolAdded({ toPixel(advance), advanceY });

    outAdvanceX = (glm::max)(outAdvanceX, (glm::max)(advanceX, int(glm::ceil(advance))));
    outAdvanceY = (glm::max)(outAdvanceY, advanceY + lineHeight);
}

}   // namespace aui
