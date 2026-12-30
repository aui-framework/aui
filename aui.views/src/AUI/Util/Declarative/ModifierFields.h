// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <bitset>

namespace ass::detail {
/** Fields owned by the current chain. A partially specified property owns only the axes or edges it sets. */
class ModifierFields {
public:
    enum Field {
        ENABLED, VISIBILITY, OPACITY, BORDER_RADIUS, VIEW_OVERFLOW, OVERFLOW_MASK, FLOATING, CURSOR, TEXT_COLOR,
        FIXED_WIDTH, FIXED_HEIGHT, MIN_WIDTH, MIN_HEIGHT, MAX_WIDTH, MAX_HEIGHT, EXPANDING_X, EXPANDING_Y,
        PADDING_LEFT, PADDING_TOP, PADDING_RIGHT, PADDING_BOTTOM,
        MARGIN_LEFT, MARGIN_TOP, MARGIN_RIGHT, MARGIN_BOTTOM,
        FONT, FONT_SIZE, FONT_RENDERING, LETTER_SPACING, LINE_SPACING, TEXT_ALIGN, LAYOUT_SPACING,
        MODIFIER_FIELD_COUNT
    };

    ModifierFields() = default;
    ModifierFields(Field field) { mFields.set(field); }

    [[nodiscard]] static ModifierFields axes(Field x, Field y, bool hasX, bool hasY) {
        ModifierFields result;
        result.mFields.set(x, hasX).set(y, hasY);
        return result;
    }

    [[nodiscard]] static ModifierFields padding(const auto& edges) {
        return axes(PADDING_LEFT, PADDING_TOP, edges.left, edges.top) |
               axes(PADDING_RIGHT, PADDING_BOTTOM, edges.right, edges.bottom);
    }

    [[nodiscard]] static ModifierFields margin(const auto& edges) {
        return axes(MARGIN_LEFT, MARGIN_TOP, edges.left, edges.top) |
               axes(MARGIN_RIGHT, MARGIN_BOTTOM, edges.right, edges.bottom);
    }

    [[nodiscard]] bool operator[](Field field) const noexcept { return mFields[field]; }
    [[nodiscard]] bool empty() const noexcept { return mFields.none(); }
    bool operator==(const ModifierFields&) const = default;

    friend ModifierFields operator|(ModifierFields lhs, ModifierFields rhs) {
        lhs.mFields |= rhs.mFields;
        return lhs;
    }

    friend ModifierFields operator-(ModifierFields lhs, ModifierFields rhs) {
        lhs.mFields &= ~rhs.mFields;
        return lhs;
    }

private:
    std::bitset<MODIFIER_FIELD_COUNT> mFields;
};
}   // namespace ass::detail
