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

#include <cstdint>
#include <string>
#include <iterator>
#include <memory>
#include <glm/glm.hpp>
#include <AUI/Url/AUrl.h>
#include <AUI/Font/FontRendering.hpp>
#include <AUI/Common/AStringVector.h>
#include <AUI/Font/AFontFamily.h>
#include <AUI/Common/AByteBuffer.h>

class AString;

class AFontManager;

class FreeType;


struct FT_FaceRec_;

namespace aui {
class FreeTypeGlyphCache;
}

/**
 * @brief A font face loaded from a file or an url.
 * @details
 * Describes the font only: how its text is measured and drawn is up to the renderer, see [aui::ITextEngine].
 */
class API_AUI_VIEWS AFont {
private:
    friend class aui::FreeTypeGlyphCache;

    _<FreeType> ft;
    AString mPath;
    AByteBuffer mFontDataBuffer;
    FT_FaceRec_* mFace = nullptr;
    AFontManager* mFontManager = nullptr;
    std::unique_ptr<aui::FreeTypeGlyphCache> mGlyphCache;

public:
    AFont(AFontManager* fm, const AString& path);

    AFont(AFontManager* fm, const AUrl& url);

    ~AFont();

    AFont(const AFont&) = delete;
    AFont& operator=(const AFont&) = delete;

    /**
     * @return contents of the font file, for renderers that load fonts on their own
     */
    [[nodiscard]]
    AByteBuffer readData() const;

    /**
     * @brief Glyph bitmaps and metrics of ARender, internal.
     */
    [[nodiscard]]
    aui::FreeTypeGlyphCache& glyphCache();

    bool isHasKerning();

    [[nodiscard]]
    AString getFontFamilyName() const;

    [[nodiscard]]
    AFontFamily::Weight getFontWeight() const;

    int getAscenderHeight(unsigned size) const;

    int getDescenderHeight(unsigned size) const;

    [[nodiscard]]
    bool isBold() const;

    [[nodiscard]]
    bool isItalic() const;
};
