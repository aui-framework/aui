// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Theme.h"

namespace material {
struct Text {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> text = AString {};
    AOptional<ContentTextStyle> style;
    aui::contract::In<Color> color = ColorRole {};

    static _<ALabel> render(Text p) {
        auto label = aui::makeView(aui::Label { .text = std::move(p.text) });
        const auto colors = MaterialTheme::colors(*label);
        const auto typography = MaterialTheme::bindTypography(*label);
        const auto inherited = localTextStyle.bind(*label);
        const auto style = p.style;
        const auto color = std::move(p.color);
        const auto modifier = std::move(p.modifier);
        return aui::withModifier(std::move(label), AUI_REACT(
            *modifier | textStyle(resolveStyle(style ? *style : **inherited, *typography), colors.resolve(*color))));
    }

private:
    static typography::TextStyle resolveStyle(const ContentTextStyle& source, const Typography& typography) {
        return std::visit(aui::lambda_overloaded {
            [&typography](TypographyRole role) { return typography.*(role ? role : &Typography::bodyLarge); },
            [](const typography::TextStyle& style) { return style; },
            [](const _<APropertyPrecomputed<typography::TextStyle>>& style) { return **style; },
        }, source);
    }
};

namespace detail {
using TextSlot = std::variant<AString, _<AView>>;

inline _<AView> slotView(TextSlot slot) {
    if (auto text = std::get_if<AString>(&slot)) {
        return text->empty() ? nullptr : aui::makeView(Text { .text = std::move(*text) });
    }
    return std::get<_<AView>>(std::move(slot));
}
}   // namespace detail
}   // namespace material
