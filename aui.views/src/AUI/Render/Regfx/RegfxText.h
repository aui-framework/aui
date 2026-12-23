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

#include <string>
#include <unordered_map>
#include <vector>
#include <regfx/ftmgr.hpp>
#include <regfx/text.hpp>
#include <AUI/Font/AFontStyle.h>
#include <AUI/Font/ITextEngine.h>
#include <AUI/Render/IRenderer.h>
#include "RegfxRuntime.h"

/**
 * @brief Text of the regfx renderer: HarfBuzz shaping, font fallback and the glyph atlas of regfx.
 * @details
 * Owned by RegfxRuntime, which installs it as the current aui::ITextEngine, so layouts measure what is drawn.
 */
class RegfxTextEngine final : public aui::ITextEngine {
public:
    /**
     * @brief A shaped line of text.
     */
    struct Line {
        std::unique_ptr<regfx::Paragraph> paragraph;   // null for an empty line
        float width = 0.f;
        float baseline = 0.f;   // from the top of the paragraph
    };

    explicit RegfxTextEngine(regfx::Device& device);

    [[nodiscard]]
    regfx::FontManager& fontManager() noexcept {
        return mFontManager;
    }

    /**
     * @param text a line without line breaks
     */
    std::shared_ptr<Line> shape(const AFontStyle& style, std::u32string_view text);

    float measureLine(const AFontStyle& style, std::u32string_view line) override;

    float spaceWidth(const AFontStyle& style) override;

private:
    struct Face {
        _<AFont> font;   // keeps the key of mFaces valid
        std::string family;
        regfx::FontStyle style;
    };

    struct Key {
        const AFont* font;
        unsigned size;
        std::u32string text;
        bool operator==(const Key&) const = default;
    };

    struct KeyHash {
        size_t operator()(const Key& k) const noexcept {
            return std::hash<const void*>{}(k.font) ^ (std::hash<unsigned>{}(k.size) << 1) ^
                   (std::hash<std::u32string>{}(k.text) << 2);
        }
    };

    const Face& face(const _<AFont>& font);

    regfx::FtLibrary mLibrary;
    regfx::FontManager mFontManager;
    regfx::Arc<regfx::FontCollection> mCollection;
    std::unordered_map<const AFont*, Face> mFaces;
    std::unordered_map<Key, std::shared_ptr<Line>, KeyHash> mCache;
};

_<IRenderer::IMultiStringCanvas> newRegfxMultiStringCanvas(const _<RegfxRuntime>& runtime, const AFontStyle& style);
