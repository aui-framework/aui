// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Font.h>
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/FontRendering.h>
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/ASS/Property/VerticalAlign.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/Util/Declarative/CompositionLocal.h>
#include <AUI/View/ALabel.h>

namespace material {
namespace typography {
constexpr static auto REGULAR = ":material/fonts/Roboto-Regular.ttf";
constexpr static auto MEDIUM = ":material/fonts/Roboto-Medium.ttf";

struct TextStyle {
    AMetric size;
    AMetric lineHeight;
    AMetric letterSpacing;
    const char* font = REGULAR;
};

// Compose's sp scale at the default font size, converted to points.
constexpr static TextStyle HEADLINE_LARGE { 24_pt, 30_pt, 0_pt };
constexpr static TextStyle HEADLINE_SMALL { 18_pt, 24_pt, 0_pt };
constexpr static TextStyle TITLE_MEDIUM { 12_pt, 18_pt, 0.1125_pt, MEDIUM };
constexpr static TextStyle BODY_LARGE { 12_pt, 18_pt, 0.375_pt };
constexpr static TextStyle BODY_MEDIUM { 10.5_pt, 15_pt, 0.1875_pt };
constexpr static TextStyle BODY_SMALL { 9_pt, 12_pt, 0.3_pt };
constexpr static TextStyle LABEL_LARGE { 10.5_pt, 15_pt, 0.075_pt, MEDIUM };
}   // namespace typography

namespace layout {
constexpr static AMetric OUTLINE = 1_dp;
constexpr static AMetric ACTIVE_OUTLINE = 2_dp;
constexpr static AMetric TEXT_BUTTON_PADDING = 12_dp;
constexpr static AMetric CHECKBOX_RADIUS = 2_dp;
constexpr static AMetric TOUCH_TARGET = 48_dp;
constexpr static AMetric BUTTON_HEIGHT = 40_dp;
constexpr static AMetric BUTTON_RADIUS = 20_dp;
constexpr static AMetric BUTTON_PADDING = 24_dp;
constexpr static AMetric FIELD_HEIGHT = 56_dp;
constexpr static AMetric FIELD_HORIZONTAL_INSET = 16_dp;
constexpr static AMetric FIELD_VERTICAL_INSET = 8_dp;
constexpr static AMetric FIELD_LABEL_LINE = 16_dp;
constexpr static AMetric FIELD_RADIUS = 4_dp;
constexpr static AMetric CHECKBOX_SIZE = 20_dp;
constexpr static AMetric RADIO_SIZE = 20_dp;
constexpr static AMetric STATE_LAYER = 40_dp;
constexpr static AMetric POSTER_GAP = 8_dp;
constexpr static AMetric GAP = 12_dp;
constexpr static AMetric ICON_SIZE = 20_dp;
constexpr static AMetric SESSION_GAP = 20_dp;
constexpr static AMetric PRICE_INSET = 18_dp;
constexpr static AMetric PRICE_RADIUS = 16_dp;
constexpr static AMetric CARD_RADIUS = 28_dp;
constexpr static AMetric CARD_INSET = 28_dp;
constexpr static AMetric CARD_HEIGHT = 452_dp;
constexpr static AMetric CARD_WIDTH = 388_dp;
constexpr static AMetric POSTER_WIDTH = 344_dp;
constexpr static AMetric IMAGE_HEIGHT = 232_dp;
constexpr static AMetric WINDOW_WIDTH = 816_dp;
constexpr static AMetric WINDOW_HEIGHT = 508_dp;
}   // namespace layout

namespace color {
constexpr static AColor PRIMARY = 0x6750a4_rgb;
constexpr static AColor ON_PRIMARY = 0xffffff_rgb;
constexpr static AColor PRIMARY_CONTAINER = 0xeaddff_rgb;
constexpr static AColor ON_PRIMARY_CONTAINER = 0x21005d_rgb;
constexpr static AColor SURFACE = 0xfffbfe_rgb;
constexpr static AColor SURFACE_CONTAINER = 0xf3edf7_rgb;
constexpr static AColor SURFACE_CONTAINER_HIGHEST = 0xe6e0e9_rgb;
constexpr static AColor ON_SURFACE = 0x1d1b20_rgb;
constexpr static AColor ON_SURFACE_VARIANT = 0x49454f_rgb;
constexpr static AColor OUTLINE = 0x79747e_rgb;
constexpr static AColor ERROR_COLOR = 0xb3261e_rgb;
}   // namespace color

inline const aui::CompositionLocal<AColor> localContentColor { color::ON_SURFACE };

inline aui::Modifier textAppearance(typography::TextStyle style, AColor ink = localContentColor.current()) {
    using namespace ass;
    return aui::Modifier {} | Font { style.font } | FontSize { style.size } | LetterSpacing { style.letterSpacing }
         | FontRendering::FRACTIONAL | TextColor { ink } | VerticalAlign::FONT_CENTER;
}

inline aui::Modifier textStyle(typography::TextStyle style, AColor ink = localContentColor.current()) {
    return textAppearance(style, ink) | ass::FixedSize { {}, style.lineHeight };
}
}   // namespace material
