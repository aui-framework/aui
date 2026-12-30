// SPDX-License-Identifier: MPL-2.0
#pragma once

/// [projectTheme]
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/Util/AAngleRadians.h>
#include <AUI/Util/Declarative/Modifier.h>

namespace my_org {
namespace colors {
constexpr static AColor CANVAS = 0xf7f8fd_rgb;
constexpr static AColor INK = 0x20203a_rgb;
constexpr static AColor FIELD_TEXT = 0x191b34_rgb;
constexpr static AColor PREFIX = 0x736b97_rgb;
constexpr static AColor OUTLINE = 0xd8dbe8_rgb;
constexpr static AColor FOCUS = 0x7654ed_rgb;
constexpr static AColor SCROLLBAR = 0xc0bce2_rgb;
constexpr static AColor BADGE = 0xebe6ff_rgb;
constexpr static AColor BADGE_TEXT = 0x6246d9_rgb;
constexpr static AColor NEUTRAL = 0xe9e9f4_rgb;
constexpr static AColor DARK_START = 0x202039_rgb;
constexpr static AColor DARK_END = 0x323154_rgb;
constexpr static AColor VIOLET = 0x5644ee_rgb;
constexpr static AColor MAGENTA = 0xc346df_rgb;
constexpr static float HOVER_TINT = 0.1f;
constexpr static float PRESS_SHADE = 0.12f;
constexpr static auto BUTTON_ANGLE = 105_deg;
constexpr static auto CARD_ANGLE = 135_deg;
}   // namespace colors

namespace typography {
constexpr static AMetric CAPTION = 9_pt;
constexpr static AMetric SMALL = 10.5_pt;
constexpr static AMetric DETAIL = 11.25_pt;
constexpr static AMetric BODY = 12_pt;
constexpr static AMetric EMPHASIS = 12.75_pt;
constexpr static AMetric TITLE = 18_pt;
constexpr static AMetric DISPLAY = 25.5_pt;

inline ass::Modifier text(AMetric size, AColor color = colors::INK) {
    return ass::Modifier {} | ass::FontSize { size } | ass::TextColor { color };
}
}   // namespace typography

namespace layout {
constexpr static AMetric CONTROL_RADIUS = 14_dp;
constexpr static AMetric CONTROL_PADDING = 8_dp;
constexpr static AMetric BUTTON_INSET = 18_dp;
constexpr static AMetric BUTTON_HEIGHT = 52_dp;
constexpr static AMetric COMPACT_HEIGHT = 36_dp;
constexpr static AMetric FIELD_INSET = 16_dp;
constexpr static AMetric FIELD_HEIGHT = 50_dp;
constexpr static AMetric FIELD_GAP = 14_dp;
constexpr static AMetric OUTLINE = 1_dp;
constexpr static AMetric SCROLLBAR = 6_dp;
constexpr static AMetric MIN_THUMB = 10_dp;

constexpr static AMetric GAP_SMALL = 8_dp;
constexpr static AMetric GAP = 10_dp;
constexpr static AMetric GAP_LARGE = 12_dp;
constexpr static AMetric SMALL_ICON_SIZE = 16_dp;
constexpr static AMetric ICON = 18_dp;
constexpr static AMetric ICON_LARGE = 22_dp;
constexpr static AMetric LOGO = 36_dp;
constexpr static AMetric BADGE_RADIUS = 8_dp;
constexpr static AMetric BADGE_VERTICAL = 4_dp;
constexpr static AMetric BADGE_HORIZONTAL = 9_dp;

constexpr static AMetric WINDOW_WIDTH = 756_dp;
constexpr static AMetric WINDOW_HEIGHT = 520_dp;
constexpr static AMetric PAGE_PADDING = 30_dp;
constexpr static AMetric SECTION_GAP = 24_dp;
constexpr static AMetric COLUMN_GAP = 32_dp;
constexpr static AMetric COLUMN_HEIGHT = 390_dp;
constexpr static AMetric EDITOR_WIDTH = 308_dp;
constexpr static AMetric CARD_RADIUS = 26_dp;
constexpr static AMetric CARD_PADDING = 24_dp;
constexpr static AMetric ART_WIDTH = 296_dp;
constexpr static AMetric ART_HEIGHT = 216_dp;
}   // namespace layout
}   // namespace my_org
/// [projectTheme]
