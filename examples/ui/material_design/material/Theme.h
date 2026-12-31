// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Font.h>
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/FontRendering.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/ASS/Property/VerticalAlign.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/Util/Declarative/CompositionLocal.h>
#include <AUI/View/ALabel.h>

namespace material {
namespace typography {
inline constexpr AStringView REGULAR = ":material/fonts/Roboto-Regular.ttf";
inline constexpr AStringView MEDIUM = ":material/fonts/Roboto-Medium.ttf";

struct TextStyle {
    AMetric size;
    AMetric lineHeight;
    AMetric letterSpacing;
    AStringView font = REGULAR;
};

// Compose's sp scale at the default font size, converted to points.
inline constexpr TextStyle HEADLINE_LARGE { 24_pt, 30_pt, 0_pt };
inline constexpr TextStyle HEADLINE_SMALL { 18_pt, 24_pt, 0_pt };
inline constexpr TextStyle TITLE_MEDIUM { 12_pt, 18_pt, 0.1125_pt, MEDIUM };
inline constexpr TextStyle BODY_LARGE { 12_pt, 18_pt, 0.375_pt };
inline constexpr TextStyle BODY_MEDIUM { 10.5_pt, 15_pt, 0.1875_pt };
inline constexpr TextStyle BODY_SMALL { 9_pt, 12_pt, 0.3_pt };
inline constexpr TextStyle LABEL_LARGE { 10.5_pt, 15_pt, 0.075_pt, MEDIUM };
}   // namespace typography

namespace layout {
inline constexpr AMetric OUTLINE = 1_dp;
inline constexpr AMetric ACTIVE_OUTLINE = 2_dp;
inline constexpr AMetric TEXT_BUTTON_PADDING = 12_dp;
inline constexpr AMetric CHECKBOX_RADIUS = 2_dp;
inline constexpr AMetric TOUCH_TARGET = 48_dp;
inline constexpr AMetric BUTTON_HEIGHT = 40_dp;
inline constexpr AMetric BUTTON_PADDING = 24_dp;
inline constexpr AMetric FIELD_HEIGHT = 56_dp;
inline constexpr AMetric FIELD_HORIZONTAL_INSET = 16_dp;
inline constexpr AMetric FIELD_VERTICAL_INSET = 8_dp;
inline constexpr AMetric FIELD_LABEL_LINE = 16_dp;
inline constexpr AMetric FIELD_RADIUS = 4_dp;
inline constexpr AMetric MARK_SIZE = 20_dp;
inline constexpr AMetric STATE_LAYER = 40_dp;
}   // namespace layout

namespace opacity {
inline constexpr float HOVER = 0.08f;
inline constexpr float FOCUS = 0.12f;
inline constexpr float PRESS = 0.16f;
}   // namespace opacity

namespace color {
inline constexpr AColor PRIMARY = 0x6750a4_rgb;
inline constexpr AColor ON_PRIMARY = 0xffffff_rgb;
inline constexpr AColor PRIMARY_CONTAINER = 0xeaddff_rgb;
inline constexpr AColor ON_PRIMARY_CONTAINER = 0x21005d_rgb;
inline constexpr AColor SURFACE = 0xfef7ff_rgb;
inline constexpr AColor SURFACE_CONTAINER = 0xf3edf7_rgb;
inline constexpr AColor SURFACE_CONTAINER_HIGHEST = 0xe6e0e9_rgb;
inline constexpr AColor ON_SURFACE = 0x1d1b20_rgb;
inline constexpr AColor ON_SURFACE_VARIANT = 0x49454f_rgb;
inline constexpr AColor OUTLINE = 0x79747e_rgb;
inline constexpr AColor ERROR_COLOR = 0xb3261e_rgb;
}   // namespace color

inline const aui::CompositionLocal<AColor> localContentColor { color::ON_SURFACE };

inline aui::Modifier textAppearance(typography::TextStyle style, AColor ink = localContentColor.current()) {
    using namespace ass;
    return aui::Modifier {} | Font { AString(style.font) } | FontSize { style.size }
           | LetterSpacing { style.letterSpacing } | FontRendering::FRACTIONAL
           | TextColor { ink } | VerticalAlign::FONT_CENTER;
}

inline aui::Modifier textStyle(typography::TextStyle style, AColor ink = localContentColor.current()) {
    return textAppearance(style, ink) | ass::FixedSize { {}, style.lineHeight };
}
}   // namespace material
