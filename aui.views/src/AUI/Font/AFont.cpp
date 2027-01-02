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
#include <freetype/ftoutln.h>
#if AUI_HAS_HARFBUZZ
#include <hb-ft.h>
#include <hb-ot.h>
#include <unordered_map>
#endif
#include "AUI/Font/FreeType.h"
#include "AUI/Platform/AFontManager.h"
#include "AUI/Logging/ALogger.h"
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include "AUI/Common/AStringVector.h"
#include "AFont.h"

namespace {
/**
 * @brief Programs the pixel size on the currently selected face.
 *
 * Glyph loading and kerning share the cached primary face size in 1/64 px units.
 * Bitmap fallback faces still select an integer strike.
 */
bool programPixelSize(FT_Face& face,
                      FT_Face primaryFace,
                      unsigned& primarySize64,
                      AFont::FontKey key) {
    const bool sizeAlreadyProgrammed = (face == primaryFace && primarySize64 == key.size64());
    if (sizeAlreadyProgrammed) {
        return true;
    }
    const auto setSize = [&] {
        if (key.fraction && FT_IS_SCALABLE(face)) {
            return FT_Set_Char_Size(face, 0, key.size64(), 72, 72);
        }
        return FT_Set_Pixel_Sizes(face, 0, key.size);
    };
    if (setSize() != 0) {
        bool strikeSelected = false;
        if (face != primaryFace && !(face->face_flags & FT_FACE_FLAG_SCALABLE) && face->num_fixed_sizes > 0) {
            long bestStrike = 0;
            long bestDelta = std::numeric_limits<long>::max();
            for (FT_Int i = 0; i < face->num_fixed_sizes; ++i) {
                const long strikePx = face->available_sizes[i].y_ppem >> 6;
                const long delta = std::abs(strikePx - long(key.size));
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
            if (setSize() != 0) {
                return false;
            }
        } else if (!strikeSelected) {
            return false;
        }
    }
    if (face == primaryFace) {
        primarySize64 = key.size64();
    }
    return true;
}
}


struct AFont::PairKerning {
#if AUI_HAS_HARFBUZZ
    explicit PairKerning(FT_Face face) {
        std::unique_ptr<hb_face_t, decltype(&hb_face_destroy)> tables(hb_ft_face_create(face, nullptr), hb_face_destroy);
        font.reset(hb_font_create(tables.get()));
        hb_ot_font_set_funcs(font.get());
    }

    // Keep the cache in font units so animated font sizes can share pair adjustments.
    float adjustment(char32_t left, char32_t right, FT_UInt leftIndex, FT_UInt rightIndex, unsigned size64) {
        const auto key = (std::uint64_t(left) << 32) | right;
        if (auto it = pairs.find(key); it != pairs.end()) {
            return it->second * size64;
        }
        hb_buffer_clear_contents(buffer.get());
        const std::uint32_t pair[] = { left, right };
        hb_buffer_add_utf32(buffer.get(), pair, 2, 0, 2);
        hb_buffer_guess_segment_properties(buffer.get());
        hb_shape(font.get(), buffer.get(), nullptr, 0);

        // The layout keeps one cursor stop per input character. Only apply positioning
        // when shaping preserves both glyphs in order (no ligatures or substitutions).
        unsigned count = 0;
        const auto glyphs = hb_buffer_get_glyph_infos(buffer.get(), &count);
        float delta = 0.f;
        if (count == 2 && glyphs[0].codepoint == leftIndex && glyphs[1].codepoint == rightIndex) {
            const auto positions = hb_buffer_get_glyph_positions(buffer.get(), nullptr);
            const auto units = hb_face_get_upem(hb_font_get_face(font.get()));
            delta = (positions[0].x_advance - hb_font_get_glyph_h_advance(font.get(), leftIndex)) / (64.f * units);
        }
        if (pairs.size() >= 4096) {
            pairs.clear();
        }
        pairs.emplace(key, delta);
        return delta * size64;
    }

private:
    std::unique_ptr<hb_font_t, decltype(&hb_font_destroy)> font { nullptr, hb_font_destroy };
    std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)> buffer { hb_buffer_create(), hb_buffer_destroy };
    std::unordered_map<std::uint64_t, float> pairs;
#endif
};

AFont::AFont(AFontManager* fm, const AString& path) :
        ft(fm->mFreeType),
        mFontManager(fm) {
    if (FT_New_Face(fm->mFreeType->getFt(), path.toStdString().c_str(), 0, &mFace)) {
        throw AException("Could not load font: " + path);
    }
}

AFont::AFont(AFontManager* fm, const AUrl& url) :
        ft(fm->mFreeType),
        mFontManager(fm) {
    if (url.schema() == "file") {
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

AFont::~AFont() {
    mPairKerning.reset();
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

bool AFont::hasGlyph(char32_t codepoint) const {
    return FT_Get_Char_Index(mFace, codepoint) != 0;
}

glm::vec2 AFont::getKerning(char32_t left, char32_t right, unsigned size) {
    return getKerning(left, right, { size, FontRendering::SUBPIXEL });
}

glm::vec2 AFont::getKerning(char32_t left, char32_t right, FontKey key) {
    auto face = mFace;
    if (!programPixelSize(face, mFace, mFaceSize64, key)) {
        return { 0.f, 0.f };
    }

    FT_UInt leftIndex = FT_Get_Char_Index(mFace, left);
    FT_UInt rightIndex = FT_Get_Char_Index(mFace, right);
    if (leftIndex == 0 || rightIndex == 0) {
        return {0.f, 0.f};
    }

    FT_Vector vec2;
    const bool fractional = key.fr == FontRendering::FRACTIONAL;
#if AUI_HAS_HARFBUZZ
    if (fractional && FT_IS_SFNT(mFace) && FT_IS_SCALABLE(mFace)) {
        if (!mPairKerning) {
            mPairKerning = std::make_unique<PairKerning>(mFace);
        }
        return { mPairKerning->adjustment(left, right, leftIndex, rightIndex, key.size64()), 0.f };
    }
#endif
    const auto mode = fractional ? FT_KERNING_UNFITTED : FT_KERNING_DEFAULT;
    if (FT_Get_Kerning(mFace, leftIndex, rightIndex, mode, &vec2) != 0) {
        return {0.f, 0.f};
    }

    if (fractional) {
        return {vec2.x / 64.f, vec2.y / 64.f};
    }
    return {vec2.x >> 6, vec2.y >> 6};
}

AFont::Character AFont::renderGlyph(const FontEntry& fs, AChar glyph, unsigned xPhase) {
    FontRendering fr = fs.first.fr;

    AByteBuffer data;
    glm::vec2 charSize{0.f};
    glm::vec2 hBearing{0.f};
    float hAdvance = 0.f;
    glm::vec2 vBearing{0.f};
    float vAdvance = 0.f;
    int width = 0;
    int height = 0;

    FT_Face face = nullptr;
    if (hasGlyph(glyph.codepoint())) {
        face = mFace;
    } else if (mFontManager) {
        face = mFontManager->getFallbackFace(glyph.codepoint());
    }
    if (!face) {
        face = mFace;
    }

    if (!programPixelSize(face, mFace, mFaceSize64, fs.first)) {
        return Character{
            .glyphFailed = true,
        };
    }

    FT_Int32 flags = xPhase == 0 ? FT_LOAD_RENDER : FT_LOAD_DEFAULT;

    if (fr == FontRendering::SUBPIXEL)
        flags |= FT_LOAD_TARGET_LCD;
    if (fr == FontRendering::NEAREST)
        flags |= FT_LOAD_TARGET_MONO;

    if (fr == FontRendering::FRACTIONAL)
        flags |= FT_LOAD_TARGET_LIGHT;

    FT_Error e = FT_Load_Char(face, glyph.codepoint(), flags);
    if (!e && xPhase != 0 && face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
        FT_Outline_Translate(&face->glyph->outline, xPhase * (64 / HORIZONTAL_SUBPIXEL_STEPS), 0);
        e = FT_Render_Glyph(face->glyph, FT_RENDER_MODE_LIGHT);
    }
    if (e) {
        ALogger::debug("Font") << "FT_Load_Char failed for U+"
                               << std::hex << std::uint32_t(glyph.codepoint()) << " (error " << std::dec << e << ")";
        return Character{
            .glyphFailed = true,
        };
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
        } else {
            data.reserve(g->bitmap.rows * g->bitmap.pitch);

            for (unsigned r = 0; r < g->bitmap.rows; ++r) {
                unsigned char* bufPtr = g->bitmap.buffer + r * g->bitmap.pitch;
                data.write(reinterpret_cast<const char*>(bufPtr), g->bitmap.width);
            }
        }
    }

    charSize = { div * g->metrics.width, div * g->metrics.height };
    hBearing = { static_cast<float>(g->bitmap_left), static_cast<float>(g->bitmap_top) };
    hAdvance = fr == FontRendering::FRACTIONAL && FT_IS_SCALABLE(face)
                   ? float(g->linearHoriAdvance) / 65536.f
                   : div * g->metrics.horiAdvance;
    vBearing = { div * g->metrics.vertBearingX, div * g->metrics.vertBearingY };
    vAdvance = div * g->metrics.vertAdvance;

    if (data.empty()) {
        return Character{
            .image = nullptr,
            .size = charSize,
            .horizontal = {
              .bearing = hBearing,
              .advance = hAdvance,
            },
            .vertical = {
              .bearing = vBearing,
              .advance = vAdvance,
            },
        };
    }

    int imageFormat = APixelFormat::BYTE;
    if (fr == FontRendering::SUBPIXEL)
        imageFormat |= APixelFormat::RGB;
    else
        imageFormat |= APixelFormat::R;

    return Character{
        .image = _new<AImage>(data, glm::uvec2(width, height), imageFormat),
        .size = charSize,
        .horizontal = {
          .bearing = hBearing,
          .advance = hAdvance,
        },
        .vertical = {
          .bearing = vBearing,
          .advance = vAdvance,
        },
    };
}

AFont::Character& AFont::getCharacter(const FontEntry& charset, AChar glyph) {
    return getCharacterAtPhase(charset, glyph, 0);
}

AFont::Character& AFont::getCharacterAtPhase(const FontEntry& charset, AChar glyph, unsigned xPhase) {
    // Unicode code points fit in 21 bits. Store shifts in the high bits of the glyph cache key.
    const char32_t key = glyph.codepoint() | (xPhase << 21);
    auto& chars = charset.second.characters;
    if (auto it = chars.find(key); it != chars.end()) {
        return it->second;
    }
    return chars.emplace(key, renderGlyph(charset, glyph, xPhase)).first->second;
}

AFont::GlyphMetrics AFont::getCharacterMetrics(const FontEntry& charset, AChar glyph) {
    const Character& ch = getCharacter(charset, glyph);
    return { ch.horizontal.advance, ch.glyphFailed, !ch.empty() };
}

int AFont::length(const FontEntry& charset, AStringView text) {
    return length(charset, text.utf8().begin(), text.utf8().end());
}

int AFont::length(const FontEntry& charset, std::u32string_view text) {
    return length(charset, text.begin(), text.end());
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

float AFont::getBaselineOffset(unsigned size) const {
    if (mFace->units_per_EM == 0) {
        return 0.f;
    }
    return float(mFace->ascender + mFace->descender) * float(size) / (2.f * mFace->units_per_EM);
}

int AFont::getAscenderHeight(unsigned size) const {
    if (mFace->height == 0) return 0;
    return int(mFace->ascender) * int(size) / mFace->height;
}

int AFont::getDescenderHeight(unsigned size) const {
    if (mFace->height == 0) return 0;
    return -int(mFace->descender) * int(size) / mFace->height;
}
