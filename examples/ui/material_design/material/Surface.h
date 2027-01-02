// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Theme.h"
#include <algorithm>
#include <array>
#include <AUI/Util/Declarative/Modifiers.h>

namespace material {
struct Surface {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<Color> color = &ColorScheme::surface;
    aui::contract::In<Color> contentColor = ColorRole {};
    ass::AShape shape = ass::AShapeRectangle {};

    static _<AViewContainer> render(Surface p, aui::Children content = {}) {
        auto view = aui::makeView(aui::Stacked {});
        const auto colors = MaterialTheme::colors(*view);
        const auto modifier = std::move(p.modifier);
        const auto paint = std::move(p.color);
        const auto contentColor = std::move(p.contentColor);
        const auto shape = std::move(p.shape);
        const auto fill = aui::Modifier {} | AUI_REACT(ass::SolidFill { colors.resolve(*paint), shape });
        // Resolve inherited ink at the surface and provide the result to its children.
        auto body = aui::makeView(aui::Stacked { .modifier = aui::Modifier {} | aui::FillMaxSize {} });
        localContentColor.provide(*body, _new<APropertyPrecomputed<AColor>>(
            AUI_REACT(colors.resolve(resolveContentColor(*paint, *contentColor)))));
        view->addView(body);
        body->setViews(std::move(content));
        return aui::withModifier(std::move(view), AUI_REACT(*modifier | fill));
    }

private:
    static Color resolveContentColor(const Color& paint, const Color& explicitColor) {
        const auto inherited = Color { ColorRole {} };
        if (explicitColor != inherited) {
            return explicitColor;
        }
        const auto role = std::get_if<ColorRole>(&paint);
        if (!role) {
            return inherited;
        }
        constexpr auto roles = std::to_array<std::pair<ColorRole, ColorRole>>({
            { &ColorScheme::primary, &ColorScheme::onPrimary },
            { &ColorScheme::primaryContainer, &ColorScheme::onPrimaryContainer },
            { &ColorScheme::primaryFixed, &ColorScheme::onPrimaryFixed },
            { &ColorScheme::primaryFixedDim, &ColorScheme::onPrimaryFixed },
            { &ColorScheme::secondary, &ColorScheme::onSecondary },
            { &ColorScheme::secondaryContainer, &ColorScheme::onSecondaryContainer },
            { &ColorScheme::secondaryFixed, &ColorScheme::onSecondaryFixed },
            { &ColorScheme::secondaryFixedDim, &ColorScheme::onSecondaryFixed },
            { &ColorScheme::tertiary, &ColorScheme::onTertiary },
            { &ColorScheme::tertiaryContainer, &ColorScheme::onTertiaryContainer },
            { &ColorScheme::tertiaryFixed, &ColorScheme::onTertiaryFixed },
            { &ColorScheme::tertiaryFixedDim, &ColorScheme::onTertiaryFixed },
            { &ColorScheme::background, &ColorScheme::onBackground },
            { &ColorScheme::surface, &ColorScheme::onSurface },
            { &ColorScheme::surfaceBright, &ColorScheme::onSurface },
            { &ColorScheme::surfaceDim, &ColorScheme::onSurface },
            { &ColorScheme::surfaceContainer, &ColorScheme::onSurface },
            { &ColorScheme::surfaceContainerHigh, &ColorScheme::onSurface },
            { &ColorScheme::surfaceContainerHighest, &ColorScheme::onSurface },
            { &ColorScheme::surfaceContainerLow, &ColorScheme::onSurface },
            { &ColorScheme::surfaceContainerLowest, &ColorScheme::onSurface },
            { &ColorScheme::surfaceVariant, &ColorScheme::onSurfaceVariant },
            { &ColorScheme::inverseSurface, &ColorScheme::inverseOnSurface },
            { &ColorScheme::error, &ColorScheme::onError },
            { &ColorScheme::errorContainer, &ColorScheme::onErrorContainer },
        });
        const auto match = std::ranges::find(roles, *role, &decltype(roles)::value_type::first);
        return match == roles.end() ? inherited : Color { match->second };
    }
};
}   // namespace material
