// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Theme.h"
#include <AUI/ASS/Property/ImageFill.h>
#include <AUI/Util/Declarative/Modifiers.h>

namespace material {
/** A monochrome white image tinted with the current content color. */
struct Icon {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AUrl> url;
    aui::contract::In<Color> color = ColorRole {};

    static _<AView> render(Icon p) {
        auto view = aui::makeView(aui::View {});
        const auto colors = MaterialTheme::colors(*view);
        const auto url = std::move(p.url);
        const auto image = _new<APropertyPrecomputed<_<IDrawable>>>(AUI_REACT(IDrawable::fromUrl(*url)));
        const auto modifier = std::move(p.modifier);
        const auto color = std::move(p.color);
        return aui::withModifier(std::move(view), AUI_REACT(
            *modifier | aui::Size { 24_dp } | ass::ImageFill {
                .image = **image,
                .overlayColor = colors.resolve(*color),
                .sizing = ass::Sizing::CONTAIN,
            }));
    }
};
}   // namespace material
