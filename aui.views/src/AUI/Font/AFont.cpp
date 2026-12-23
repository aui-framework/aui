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

#include <freetype/ftsnames.h>
#include "AUI/Font/FreeType.h"
#include "AUI/Platform/AFontManager.h"
#include "AUI/Logging/ALogger.h"
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <AUI/Render/ARender/Text/FreeTypeText.h>
#include <AUI/IO/AFileInputStream.h>
#include "AUI/Common/AStringVector.h"
#include "AFont.h"

AFont::AFont(AFontManager* fm, const AString& path) :
        ft(fm->mFreeType),
        mPath(path),
        mFontManager(fm) {
    if (FT_New_Face(fm->mFreeType->getFt(), path.toStdString().c_str(), 0, &mFace)) {
        throw AException("Could not load font: " + path);
    }
}

AFont::AFont(AFontManager* fm, const AUrl& url) :
        ft(fm->mFreeType),
        mFontManager(fm) {
    if (url.schema() == "file") {
        mPath = url.path();
        if (FT_New_Face(fm->mFreeType->getFt(), url.path().toStdString().c_str(), 0, &mFace)) {
            throw AException("Could not load font: " + url.full());
        }
        return;
    }
    mFontDataBuffer = AByteBuffer::fromStream(url.open());

    if (FT_New_Memory_Face(fm->mFreeType->getFt(), (const FT_Byte*) mFontDataBuffer.data(), mFontDataBuffer.getSize(),
                           0, &mFace)) {
        throw AException("Could not load font: " + url.full());
    }
}

AByteBuffer AFont::readData() const {
    if (!mFontDataBuffer.empty()) {
        return mFontDataBuffer;
    }
    return AByteBuffer::fromStream(_new<AFileInputStream>(mPath));
}

aui::FreeTypeGlyphCache& AFont::glyphCache() {
    if (!mGlyphCache) {
        mGlyphCache = std::make_unique<aui::FreeTypeGlyphCache>(*this);
    }
    return *mGlyphCache;
}

AFont::~AFont() {
    if (mFace) {
        FT_Done_Face(mFace);
    }
}

bool AFont::isBold() const {
    return mFace->style_flags & FT_STYLE_FLAG_BOLD;
}

bool AFont::isItalic() const {
    return mFace->style_flags & FT_STYLE_FLAG_ITALIC;
}

bool AFont::isHasKerning() {
    return FT_HAS_KERNING(mFace);
}

AString AFont::getFontFamilyName() const {
    return mFace->family_name;
}

AFontFamily::Weight AFont::getFontWeight() const {
    if (mFace->style_flags & FT_STYLE_FLAG_BOLD)
        return AFontFamily::BOLD;
    return AFontFamily::NORMAL;
}

int AFont::getAscenderHeight(unsigned size) const {
    if (mFace->height == 0) return 0;
    return int(mFace->ascender) * int(size) / mFace->height;
}

int AFont::getDescenderHeight(unsigned size) const {
    if (mFace->height == 0) return 0;
    return -int(mFace->descender) * int(size) / mFace->height;
}
