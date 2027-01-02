// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Common/AColor.h>
#include <AUI/Render/FontRendering.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace aui::detail::glyph {
constexpr int LEVELS = 8;
constexpr int ROWS = LEVELS + 1;
using Table = std::array<std::array<std::uint8_t, 256>, ROWS>;

inline int row(FontRendering rendering, const AColor& ink) {
    if (rendering != FontRendering::FRACTIONAL) {
        return LEVELS;
    }
    const auto luma = glm::dot(glm::vec3(ink), glm::vec3(0.2126f, 0.7152f, 0.0722f));
    return std::clamp(int(luma * LEVELS), 0, LEVELS - 1);
}

// Both backends blend in encoded color space. Precompute the coverage that produces the
// linear-light result for each ink brightness, estimating the background as its inverse.
// See Skia's SkMaskGamma.cpp for the contrast model used by Compose Desktop.
inline const Table& table() {
    static const Table result = [] {
        const auto linear = [](float s) {
            return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
        };
        const auto srgb = [](float x) {
            return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - 0.055f;
        };
        Table values {};
        for (int i = 0; i < 256; ++i) {
            values[LEVELS][i] = i;
        }
        for (int level = 0; level < LEVELS; ++level) {
            const float ink = float(level) / (LEVELS - 1);
            const float background = 1.f - ink;
            const float contrast = 0.5f * linear(background);
            for (int i = 0; i < 256; ++i) {
                const float a = i / 255.f;
                const float weight = a * (1.f + contrast * (1.f - a));
                const float target = srgb(std::lerp(linear(background), linear(ink), weight));
                const float alpha = (target - background) / (ink - background);
                values[level][i] = std::uint8_t(std::lround(255.f * std::clamp(alpha, 0.f, 1.f)));
            }
        }
        return values;
    }();
    return result;
}
}   // namespace aui::detail::glyph
