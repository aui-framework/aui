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

#include <AUI/Enum/ATextAlign.h>
#include <AUI/Enum/VerticalAlign.h>
#include <AUI/Font/AFont.h>
#include <AUI/Font/FontRendering.hpp>
#include <AUI/Platform/AFontManager.h>
#include <AUI/Common/AColor.h>

class AString;

/**
 * @brief Font style.
 * @ingroup views
 */
struct API_AUI_VIEWS AFontStyle {
    _<AFont> font = AFontManager::inst().getDefaultFont();
    unsigned size = 12;
    FontRendering fontRendering = FontRendering::SUBPIXEL;
    AColor color = AColor::BLACK;
    bool lineThrough = false;
    bool overline = false;
    bool underline = false;
    bool italic = false;
    bool bold = false;
    ATextAlign align = ATextAlign::LEFT;
    int lineSpacing = 0;

    /**
     * @return width of the widest line of the text, as `aui::ITextEngine::current` measures it
     */
    template <class Iterator>
    int getWidth(Iterator begin, Iterator end) const {
        std::u32string text;
        for (; begin != end; ++begin) {
            text.push_back(AChar(*begin).codepoint());
        }
        return getWidth(std::u32string_view(text));
    }

    // constrained to actual containers so that string literals (e.g. U"text") pick the u32string_view overload. Strings
    // go to the AStringView overload: iterating an AString yields utf8 bytes, not characters.
    template <class Container>
    requires requires(const Container& c) { c.begin(); c.end(); } &&
             (!std::is_convertible_v<const Container&, AStringView>) &&
             (!std::is_convertible_v<const Container&, std::u32string_view>)
    int getWidth(const Container& container) const {
        return getWidth(container.begin(), container.end());
    }

    int getWidth(AStringView text) const;

    /**
     * @return width of the widest line of the text, rounded up to whole pixels
     */
    int getWidth(std::u32string_view text) const;

    /**
     * @return width of the widest line of the text, in fractions of a pixel as the renderer places the glyphs
     * @details
     * Text layout adds these up: rounding each word up would make the gaps between the words uneven.
     */
    [[nodiscard]]
    float measureWidth(std::u32string_view text) const;

    int getLineHeight() const { return size + lineSpacing; }

    /**
     * @return advance width of a space, in fractions of a pixel
     */
    float getSpaceWidth() const;

    int getAscenderHeight() const { return font->getAscenderHeight(size); }

    int getDescenderHeight() const { return font->getDescenderHeight(size); }

    void setFont(const _<AFont>& fontIn) { font = fontIn; }

    void setSize(unsigned int sizeIn) { size = sizeIn; }

    void setFontRendering(FontRendering fontRenderingIn) { fontRendering = fontRenderingIn; }

    AFontStyle withSize(unsigned sizeIn) const {
        return {
            .font = font,
            .size = sizeIn,
            .fontRendering = fontRendering,
            .color = color,
            .lineThrough = lineThrough,
            .overline = overline,
            .underline = underline,
            .italic = italic,
            .bold = bold,
            .align = align,
            .lineSpacing = lineSpacing
        };
    }

    /**
     * @brief Height of the area occupied by a line of text *as it looks*: ascender, descender, and the descender height
     * mirrored above the ascender (see getBaselineY for the explanation). Does not depend on lineSpacing.
     */
    [[nodiscard]]
    int getTextBlockHeight() const;

    /**
     * @brief Computes Y coordinate of the text baseline within the area starting at `top` and `height` pixels tall.
     * @param top Y coordinate of the area's top (i.e., view's top padding).
     * @param height Height of the area (i.e., view's content height).
     * @param verticalAlign DEFAULT puts the text at the top of the area; MIDDLE centers getTextBlockHeight() within.
     * @details
     * Text of a single line is placed using this function by label and text field to ensure that they look consistent.
     */
    [[nodiscard]]
    int getBaselineY(int top, int height, VerticalAlign verticalAlign) const;


    bool operator==(const AFontStyle&) const noexcept = default;
    bool operator!=(const AFontStyle&) const noexcept = default;
};
