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
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include "AUI/Common/AStringVector.h"
#include "AFont.h"

namespace {
/**
 * Programs outlines at the requested size, or selects the nearest bitmap strike.
 * Only the primary face is cached: fallback faces are shared by multiple fonts.
 */
bool programPixelSize(FT_Face& face,
                      FT_Face primaryFace,
                      unsigned& primaryPixelSize,
                      int size) {
    if (face == primaryFace && primaryPixelSize == unsigned(size)) {
        return true;
    }
    if (FT_Set_Pixel_Sizes(face, 0, size) != 0) {
        bool strikeSelected = false;
        if (face->num_fixed_sizes > 0) {
            FT_Int bestStrike = 0;
            long bestDelta = std::numeric_limits<long>::max();
            for (FT_Int i = 0; i < face->num_fixed_sizes; ++i) {
                const long delta = std::abs(face->available_sizes[i].y_ppem - long(size) * 64);
                if (delta < bestDelta) {
                    bestDelta = delta;
                    bestStrike = i;
                }
            }
            strikeSelected = FT_Select_Size(face, bestStrike) == 0;
        }
        if (!strikeSelected) {
            if (face == primaryFace) {
                return false;
            }
            face = primaryFace;
            return programPixelSize(face, primaryFace, primaryPixelSize, size);
        }
    }
    if (face == primaryFace) {
        primaryPixelSize = size;
    }
    return true;
}

float bitmapScale(FT_Face face, int size) {
    const unsigned strikeSize = face->size->metrics.y_ppem;
    return strikeSize != 0 && strikeSize != unsigned(size) ? float(size) / float(strikeSize) : 1.f;
}

/**
 * Area-filter reductions; interpolate enlargements at pixel centers.
 * Color channels remain premultiplied until filtering is finished.
 */
AByteBuffer resizeBitmap(const AByteBuffer& source, int width, int height,
                         int newWidth, int newHeight, unsigned channels) {
    AByteBuffer result;
    result.resize(size_t(newWidth) * newHeight * channels);
    const auto* input = reinterpret_cast<const std::uint8_t*>(source.data());
    auto* output = reinterpret_cast<std::uint8_t*>(result.data());
    const float ratioX = float(width) / newWidth;
    const float ratioY = float(height) / newHeight;
    for (int y = 0; y < newHeight; ++y) {
        const float top = ratioY >= 1.f ? y * ratioY : std::max(0.f, (y + 0.5f) * ratioY - 0.5f);
        const float bottom = ratioY >= 1.f ? std::min(float(height), (y + 1) * ratioY) : top + 1.f;
        for (int x = 0; x < newWidth; ++x) {
            const float left = ratioX >= 1.f ? x * ratioX : std::max(0.f, (x + 0.5f) * ratioX - 0.5f);
            const float right = ratioX >= 1.f ? std::min(float(width), (x + 1) * ratioX) : left + 1.f;
            std::array<float, 4> sums{};
            for (int sy = int(top); sy < int(std::ceil(bottom)); ++sy) {
                const float weightY = std::min(bottom, float(sy + 1)) - std::max(top, float(sy));
                for (int sx = int(left); sx < int(std::ceil(right)); ++sx) {
                    const float weight = weightY *
                        (std::min(right, float(sx + 1)) - std::max(left, float(sx)));
                    const auto* pixel = input +
                        (size_t(std::min(sy, height - 1)) * width + std::min(sx, width - 1)) * channels;
                    for (unsigned c = 0; c < channels; ++c) {
                        sums[c] += pixel[c] * weight;
                    }
                }
            }
            const float area = (right - left) * (bottom - top);
            for (unsigned c = 0; c < channels; ++c) {
                *output++ = std::uint8_t(std::clamp(std::lround(sums[c] / area), 0l, 255l));
            }
        }
    }
    return result;
}
}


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
    FT_Face face = mFace;
    if (!programPixelSize(face, mFace, mFacePixelSize, size)) {
        return {0.f, 0.f};
    }

    FT_UInt leftIndex = FT_Get_Char_Index(mFace, left);
    FT_UInt rightIndex = FT_Get_Char_Index(mFace, right);
    if (leftIndex == 0 || rightIndex == 0) {
        return {0.f, 0.f};
    }

    FT_Vector vec2;
    if (FT_Get_Kerning(mFace, leftIndex, rightIndex, FT_KERNING_DEFAULT, &vec2) != 0) {
        return {0.f, 0.f};
    }

    const float scale = FT_IS_SCALABLE(mFace) ? 1.f : bitmapScale(mFace, size);
    return {float(vec2.x >> 6) * scale, float(vec2.y >> 6) * scale};
}

AFont::Character AFont::renderGlyph(const FontEntry& fs, AChar glyph) {
    int size = fs.first.size;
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

    if (!programPixelSize(face, mFace, mFacePixelSize, size)) {
        return Character{
            .glyphFailed = true,
        };
    }

    FT_Int32 flags = FT_LOAD_RENDER | FT_LOAD_COLOR;

    if (fr == FontRendering::SUBPIXEL)
        flags |= FT_LOAD_TARGET_LCD;
    if (fr == FontRendering::NEAREST)
        flags |= FT_LOAD_TARGET_MONO;

    FT_Error e = FT_Load_Char(face, glyph.codepoint(), flags);
    if (e) {
        ALogger::debug("Font") << "FT_Load_Char failed for U+"
                               << std::hex << std::uint32_t(glyph.codepoint()) << " (error " << std::dec << e << ")";
        return Character{
            .glyphFailed = true,
        };
    }

    FT_GlyphSlot g = face->glyph;
    constexpr float FIXED_TO_PIXEL = 1.f / 64.f;

    int imageFormat = APixelFormat::R | APixelFormat::BYTE;
    unsigned channels = 1;
    if (g->bitmap.pixel_mode == FT_PIXEL_MODE_BGRA) {
        imageFormat = APixelFormat::RGBA_BYTE;
        channels = 4;
    } else if (g->bitmap.pixel_mode == FT_PIXEL_MODE_LCD) {
        imageFormat = APixelFormat::RGB_BYTE;
        channels = 3;
    }

    if (g->bitmap.width && g->bitmap.rows) {
        width = g->bitmap.width / (channels == 3 ? 3 : 1);
        height = g->bitmap.rows;
        data.resize(size_t(width) * height * channels);
        auto* output = reinterpret_cast<std::uint8_t*>(data.data());
        for (int r = 0; r < height; ++r) {
            const auto* row = g->bitmap.buffer + std::ptrdiff_t(r) * g->bitmap.pitch;
            switch (g->bitmap.pixel_mode) {
                case FT_PIXEL_MODE_MONO:
                    for (int c = 0; c < width; ++c) {
                        *output++ = (row[c / 8] & (0x80 >> (c % 8))) ? 255 : 0;
                    }
                    break;
                case FT_PIXEL_MODE_GRAY:
                    if (g->bitmap.num_grays == 256) {
                        output = std::copy_n(row, width, output);
                    } else {
                        for (int c = 0; c < width; ++c) {
                            *output++ = row[c] * 255u / std::max(1, int(g->bitmap.num_grays) - 1);
                        }
                    }
                    break;
                case FT_PIXEL_MODE_LCD:
                    output = std::copy_n(row, width * channels, output);
                    break;
                case FT_PIXEL_MODE_BGRA:
                    for (int c = 0; c < width; ++c) {
                        *output++ = row[c * 4 + 2];
                        *output++ = row[c * 4 + 1];
                        *output++ = row[c * 4];
                        *output++ = row[c * 4 + 3];
                    }
                    break;
                default:
                    ALogger::debug("Font") << "Unsupported FreeType pixel mode: " << int(g->bitmap.pixel_mode);
                    return Character{ .glyphFailed = true };
            }
        }
    }

    const float scale = bitmapScale(face, size);
    if (!data.empty() && scale != 1.f) {
        const int newWidth = std::max(1l, std::lround(width * scale));
        const int newHeight = std::max(1l, std::lround(height * scale));
        if (newWidth != width || newHeight != height) {
            data = resizeBitmap(data, width, height, newWidth, newHeight, channels);
            width = newWidth;
            height = newHeight;
        }
    }
    if (channels == 4) {
        auto* pixels = reinterpret_cast<std::uint8_t*>(data.data());
        for (size_t i = 0; i < data.getSize(); i += 4) {
            const unsigned alpha = pixels[i + 3];
            for (unsigned c = 0; c < 3; ++c) {
                pixels[i + c] = alpha == 0 ? 0 :
                    std::min(255u, (unsigned(pixels[i + c]) * 255u + alpha / 2) / alpha);
            }
        }
    }
    if (fr == FontRendering::SUBPIXEL && channels == 1 && !data.empty()) {
        const size_t pixelCount = data.getSize();
        data.resize(pixelCount * 3);
        auto* pixels = reinterpret_cast<std::uint8_t*>(data.data());
        for (size_t i = pixelCount; i > 0; --i) {
            const auto coverage = pixels[i - 1];
            auto* destination = pixels + (i - 1) * 3;
            destination[0] = destination[1] = destination[2] = coverage;
        }
        imageFormat = APixelFormat::RGB_BYTE;
    }

    charSize = glm::vec2{ FIXED_TO_PIXEL * g->metrics.width, FIXED_TO_PIXEL * g->metrics.height } * scale;
    hBearing = glm::vec2{ float(g->bitmap_left), float(g->bitmap_top) } * scale;
    hAdvance = FIXED_TO_PIXEL * g->metrics.horiAdvance * scale;
    vBearing = glm::vec2{ FIXED_TO_PIXEL * g->metrics.vertBearingX, FIXED_TO_PIXEL * g->metrics.vertBearingY } * scale;
    vAdvance = FIXED_TO_PIXEL * g->metrics.vertAdvance * scale;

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

    return Character{
        .image = _new<AImage>(std::move(data), glm::uvec2(width, height), imageFormat),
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
    auto& chars = charset.second.characters;
    if (auto it = chars.find(glyph.codepoint()); it != chars.end()) {
        return it->second;
    }
    return chars.emplace(glyph.codepoint(), renderGlyph(charset, glyph)).first->second;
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

int AFont::getAscenderHeight(unsigned size) const {
    if (mFace->height == 0) return 0;
    return int(mFace->ascender) * int(size) / mFace->height;
}

int AFont::getDescenderHeight(unsigned size) const {
    if (mFace->height == 0) return 0;
    return -int(mFace->descender) * int(size) / mFace->height;
}
