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

#include <freetype/ftsnames.h>
#include "FreeTypeText.h"
#include "AUI/Font/FreeType.h"
#include "AUI/Platform/AFontManager.h"
#include "AUI/Logging/ALogger.h"
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include "AUI/Common/AStringVector.h"

namespace {
/**
 * @brief Programs the pixel size on the currently selected face.
 *
 * The primary face's size is cached (primaryPixelSize) so the metric-
 * recomputing FT_Set_Pixel_Sizes call is skipped when the size is already
 * programmed (getKerning uses the same guard). Fallback bitmap faces get
 * the strike closest to the requested size.
 */
bool programPixelSize(FT_Face& face,
                      FT_Face primaryFace,
                      unsigned& primaryPixelSize,
                      int size) {
    const bool sizeAlreadyProgrammed = (face == primaryFace && primaryPixelSize == unsigned(size));
    if (sizeAlreadyProgrammed) {
        return true;
    }
    if (FT_Set_Pixel_Sizes(face, 0, size) != 0) {
        bool strikeSelected = false;
        if (face != primaryFace && !(face->face_flags & FT_FACE_FLAG_SCALABLE) && face->num_fixed_sizes > 0) {
            long bestStrike = 0;
            long bestDelta = std::numeric_limits<long>::max();
            for (FT_Int i = 0; i < face->num_fixed_sizes; ++i) {
                const long strikePx = face->available_sizes[i].y_ppem >> 6;
                const long delta = std::abs(strikePx - long(size));
                if (delta < bestDelta) {
                    bestDelta = delta;
                    bestStrike = i;
                }
            }
            if (bestDelta == 0) {
                strikeSelected = FT_Select_Size(face, bestStrike) == 0;
            }
        }
        if (!strikeSelected && face != primaryFace) {
            face = primaryFace;
            if (FT_Set_Pixel_Sizes(face, 0, size) != 0) {
                return false;
            }
        } else if (!strikeSelected) {
            return false;
        }
    }
    if (face == primaryFace) {
        primaryPixelSize = size;
    }
    return true;
}
}

aui::FreeTypeGlyph& aui::FreeTypeGlyphCache::glyph(unsigned size, FontRendering rendering, AChar c) {
    auto& glyphs = mGlyphs[(size << 2) | unsigned(rendering)];
    if (auto it = glyphs.find(c.codepoint()); it != glyphs.end()) {
        return it->second;
    }
    return glyphs.emplace(c.codepoint(), render(size, rendering, c)).first->second;
}

float aui::FreeTypeGlyphCache::kerning(char32_t left, char32_t right, unsigned size) {
    FT_Face face = mFont.mFace;
    if (size != mFacePixelSize) {
        if (FT_Set_Pixel_Sizes(face, 0, size) != 0) {
            return 0.f;
        }
        mFacePixelSize = size;
    }

    FT_UInt leftIndex = FT_Get_Char_Index(face, left);
    FT_UInt rightIndex = FT_Get_Char_Index(face, right);
    if (leftIndex == 0 || rightIndex == 0) {
        return 0.f;
    }

    FT_Vector vec2;
    if (FT_Get_Kerning(face, leftIndex, rightIndex, FT_KERNING_DEFAULT, &vec2) != 0) {
        return 0.f;
    }

    return float(vec2.x >> 6);
}

aui::FreeTypeGlyph aui::FreeTypeGlyphCache::render(unsigned size, FontRendering fr, AChar glyph) {
    FT_Face mFace = mFont.mFace;
    AFontManager* mFontManager = mFont.mFontManager;

    AByteBuffer data;
    APixelFormat imageFormat = APixelFormat::UNKNOWN;
    glm::vec2 hBearing{0.f};
    float hAdvance = 0.f;
    int width = 0;
    int height = 0;

    FT_Face face = nullptr;
    if (FT_Get_Char_Index(mFace, glyph.codepoint()) != 0) {
        face = mFace;
    } else if (mFontManager) {
        face = mFontManager->getFallbackFace(glyph.codepoint());
    }
    if (!face) {
        face = mFace;
    }

    if (!programPixelSize(face, mFace, mFacePixelSize, size)) {
        return FreeTypeGlyph { .failed = true };
    }

    FT_Int32 flags = FT_LOAD_RENDER;

    if (fr == FontRendering::SUBPIXEL)
        flags |= FT_LOAD_TARGET_LCD;
    if (fr == FontRendering::NEAREST)
        flags |= FT_LOAD_TARGET_MONO;

    FT_Error e = FT_Load_Char(face, glyph.codepoint(), flags);
    if (e) {
        ALogger::debug("Font") << "FT_Load_Char failed for U+"
                               << std::hex << std::uint32_t(glyph.codepoint()) << " (error " << std::dec << e << ")";
        return FreeTypeGlyph { .failed = true };
    }

    FT_GlyphSlot g = face->glyph;
    const float div = 1.f / 64.f;

    if (g->bitmap.width && g->bitmap.rows) {
        width = g->bitmap.width;
        if (fr == FontRendering::SUBPIXEL)
            width /= 3;
        height = g->bitmap.rows;

        if (fr == FontRendering::NEAREST) {
            data.resize(g->bitmap.rows * g->bitmap.width);

            for (unsigned r = 0; r < g->bitmap.rows; ++r) {
                unsigned char* bufPtr = g->bitmap.buffer + r * g->bitmap.pitch;
                for (unsigned c = 0; c < g->bitmap.width; ++c) {
                    data.at<std::uint8_t>(c + r * g->bitmap.width) = (bufPtr[c / 8] & (0b10000000 >> (c % 8))) ? 255
                                                                                                               : 0;
                }
            }
            imageFormat = APixelFormat::R8_UNORM;
        } else if (fr == FontRendering::SUBPIXEL) {
            data.reserve(g->bitmap.rows * width * 4);

            for (unsigned r = 0; r < g->bitmap.rows; ++r) {
                unsigned char* bufPtr = g->bitmap.buffer + r * g->bitmap.pitch;
                for (unsigned c = 0; c < width; ++c) {
                    data.write(reinterpret_cast<const char*>(bufPtr + c * 3), 3);
                    std::uint8_t alpha = 255;
                    data.write(reinterpret_cast<const char*>(&alpha), 1);
                }
            }
            imageFormat = APixelFormat::R8G8B8A8_UNORM;
        } else {
            data.reserve(g->bitmap.rows * g->bitmap.pitch);

            for (unsigned r = 0; r < g->bitmap.rows; ++r) {
                unsigned char* bufPtr = g->bitmap.buffer + r * g->bitmap.pitch;
                data.write(reinterpret_cast<const char*>(bufPtr), g->bitmap.width);
            }
            imageFormat = APixelFormat::R8_UNORM;
        }
    }

    hBearing = { static_cast<float>(g->bitmap_left), static_cast<float>(g->bitmap_top) };
    hAdvance = div * g->metrics.horiAdvance;

    if (data.empty()) {
        return FreeTypeGlyph { .bearing = hBearing, .advance = hAdvance };
    }

    return FreeTypeGlyph {
        .image = _new<AImage>(data, glm::uvec2(width, height), imageFormat),
        .bearing = hBearing,
        .advance = hAdvance,
    };
}

float aui::FreeTypeTextEngine::measureLine(const AFontStyle& style, std::u32string_view line) {
    auto& cache = style.font->glyphCache();
    const bool hasKerning = style.font->isHasKerning();
    const float space = float(spaceWidth(style));
    float advance = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == U' ') {
            advance += space;
            continue;
        }
        if (hasKerning && i + 1 < line.size()) {
            advance += cache.kerning(line[i], line[i + 1], style.size);
        }
        advance += cache.glyph(style.size, style.fontRendering, line[i]).effectiveAdvance(space);
    }
    return advance;
}
